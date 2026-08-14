#include "instrument.hpp"
#include "vxi11.hpp"

#include <array>
#include <cstring>
#include <string>
#include <vector>

#include "driver/gpio.h"
#include "driver/uart.h"
#include "esp_eth.h"
#include "esp_eth_mac_esp.h"
#include "esp_eth_phy.h"
#include "esp_event.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_system.h"
#include "lwip/sockets.h"
#include "mdns.h"
#include "nvs_flash.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

namespace {
constexpr char TAG[] = "instrument";
constexpr int SCPI_PORT = 5025;
constexpr gpio_num_t PHY_INTERRUPT = GPIO_NUM_35;
constexpr std::array<gpio_num_t, 8> USER_GPIO = {
    GPIO_NUM_4, GPIO_NUM_5, GPIO_NUM_12, GPIO_NUM_13,
    GPIO_NUM_14, GPIO_NUM_15, GPIO_NUM_32, GPIO_NUM_33};

class Esp32Device final : public instrument::Device {
public:
    Esp32Device() { directions_.fill(instrument::GpioDirection::Input); polarities_.fill(instrument::GpioPolarity::Normal); }

    std::string identity() const override { return "OpenAI,CII-ESP32,00000001,0.1.0"; }
    bool gpio_config(unsigned ch, instrument::GpioDirection dir) override {
        if (ch >= USER_GPIO.size()) return false;
        directions_[ch] = dir;
        gpio_set_direction(USER_GPIO[ch], dir == instrument::GpioDirection::Output ? GPIO_MODE_OUTPUT : GPIO_MODE_INPUT);
        return true;
    }
    bool gpio_polarity(unsigned ch, instrument::GpioPolarity polarity) override {
        if (ch >= USER_GPIO.size()) return false;
        polarities_[ch] = polarity;
        return true;
    }
    bool gpio_write(unsigned ch, bool logical) override {
        if (ch >= USER_GPIO.size() || directions_[ch] != instrument::GpioDirection::Output) return false;
        const bool physical = logical ^ (polarities_[ch] == instrument::GpioPolarity::Inverted);
        return gpio_set_level(USER_GPIO[ch], physical) == ESP_OK;
    }
    bool gpio_read(unsigned ch, bool &logical) const override {
        if (ch >= USER_GPIO.size()) return false;
        logical = static_cast<bool>(gpio_get_level(USER_GPIO[ch])) ^ (polarities_[ch] == instrument::GpioPolarity::Inverted);
        return true;
    }
    bool set_i32(unsigned ch, int32_t value) override { if (ch >= i32_.size()) return false; i32_[ch] = value; return true; }
    bool get_i32(unsigned ch, int32_t &value) const override { if (ch >= i32_.size()) return false; value = i32_[ch]; return true; }
    bool set_u32(unsigned ch, uint32_t value) override { if (ch >= u32_.size()) return false; u32_[ch] = value; return true; }
    bool get_u32(unsigned ch, uint32_t &value) const override { if (ch >= u32_.size()) return false; value = u32_[ch]; return true; }
    bool set_analog(unsigned ch, double value) override { if (ch >= analog_.size()) return false; analog_[ch] = value; return true; }
    bool get_analog(unsigned ch, double &value) const override { if (ch >= analog_.size()) return false; value = analog_[ch]; return true; }

private:
    std::array<instrument::GpioDirection, USER_GPIO.size()> directions_{};
    std::array<instrument::GpioPolarity, USER_GPIO.size()> polarities_{};
    std::array<int32_t, 16> i32_{};
    std::array<uint32_t, 16> u32_{};
    std::array<double, 8> analog_{};
};

Esp32Device device;
instrument::ScpiEngine scpi(device);
SemaphoreHandle_t scpi_mutex;

std::string execute_locked(const std::string &line) {
    xSemaphoreTake(scpi_mutex, portMAX_DELAY);
    auto result = scpi.execute(line);
    xSemaphoreGive(scpi_mutex);
    return result;
}

void uart_task(void *) {
    std::string line;
    uint8_t byte;
    while (true) {
        if (uart_read_bytes(UART_NUM_0, &byte, 1, pdMS_TO_TICKS(100)) != 1) continue;
        if (byte == '\n' || byte == '\r') {
            if (!line.empty()) {
                const auto response = execute_locked(line);
                if (!response.empty()) uart_write_bytes(UART_NUM_0, response.data(), response.size());
                line.clear();
            }
        } else if (line.size() < 511) line.push_back(static_cast<char>(byte));
    }
}

void client_task(void *arg) {
    const int socket_fd = static_cast<int>(reinterpret_cast<intptr_t>(arg));
    std::string pending;
    char buffer[256];
    while (true) {
        const int received = recv(socket_fd, buffer, sizeof(buffer), 0);
        if (received <= 0) break;
        pending.append(buffer, received);
        size_t newline;
        while ((newline = pending.find_first_of("\r\n")) != std::string::npos) {
            const auto line = pending.substr(0, newline);
            pending.erase(0, newline + 1);
            while (!pending.empty() && (pending.front() == '\r' || pending.front() == '\n')) pending.erase(0, 1);
            const auto response = execute_locked(line);
            if (!response.empty()) send(socket_fd, response.data(), response.size(), 0);
        }
    }
    shutdown(socket_fd, SHUT_RDWR);
    close(socket_fd);
    vTaskDelete(nullptr);
}

void tcp_server_task(void *) {
    const int server = socket(AF_INET, SOCK_STREAM, IPPROTO_IP);
    int reuse = 1;
    setsockopt(server, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(SCPI_PORT);
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    ESP_ERROR_CHECK(bind(server, reinterpret_cast<sockaddr *>(&address), sizeof(address)) == 0 ? ESP_OK : ESP_FAIL);
    ESP_ERROR_CHECK(listen(server, 4) == 0 ? ESP_OK : ESP_FAIL);
    while (true) {
        const int client = accept(server, nullptr, nullptr);
        if (client >= 0) xTaskCreate(client_task, "scpi_client", 4096, reinterpret_cast<void *>(client), 5, nullptr);
    }
}

struct RpcClientContext {
    int socket_fd;
    vxi11::Service service;
};

struct RpcServerConfig {
    uint16_t port;
    vxi11::Service service;
    const char *task_name;
};

bool send_all(int socket_fd, const std::vector<uint8_t> &data) {
    size_t sent = 0;
    while (sent < data.size()) {
        const int result = send(socket_fd, data.data() + sent, data.size() - sent, 0);
        if (result <= 0) return false;
        sent += static_cast<size_t>(result);
    }
    return true;
}

void rpc_client_task(void *arg) {
    auto *context = static_cast<RpcClientContext *>(arg);
    const int socket_fd = context->socket_fd;
    const auto service = context->service;
    delete context;
    vxi11::RpcDispatcher dispatcher(service, execute_locked);
    vxi11::RpcRecordStream stream;
    uint8_t buffer[512];
    bool connected = true;
    while (connected) {
        const int received = recv(socket_fd, buffer, sizeof(buffer), 0);
        if (received <= 0 || !stream.feed(buffer, static_cast<size_t>(received))) break;
        std::vector<uint8_t> call;
        while (stream.pop(call)) {
            const auto response = vxi11::frame_record(dispatcher.dispatch(call));
            if (!send_all(socket_fd, response)) { connected = false; break; }
        }
    }
    shutdown(socket_fd, SHUT_RDWR);
    close(socket_fd);
    vTaskDelete(nullptr);
}

void rpc_server_task(void *arg) {
    const auto *config = static_cast<const RpcServerConfig *>(arg);
    const int server = socket(AF_INET, SOCK_STREAM, IPPROTO_IP);
    int reuse = 1;
    setsockopt(server, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(config->port);
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    ESP_ERROR_CHECK(bind(server, reinterpret_cast<sockaddr *>(&address), sizeof(address)) == 0 ? ESP_OK : ESP_FAIL);
    ESP_ERROR_CHECK(listen(server, 4) == 0 ? ESP_OK : ESP_FAIL);
    while (true) {
        const int client = accept(server, nullptr, nullptr);
        if (client < 0) continue;
        auto *context = new RpcClientContext{client, config->service};
        if (xTaskCreate(rpc_client_task, config->task_name, 8192, context, 5, nullptr) != pdPASS) {
            close(client);
            delete context;
        }
    }
}

void portmap_udp_task(void *) {
    const int socket_fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(vxi11::PORTMAP_PORT);
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    ESP_ERROR_CHECK(bind(socket_fd, reinterpret_cast<sockaddr *>(&address), sizeof(address)) == 0 ? ESP_OK : ESP_FAIL);
    vxi11::RpcDispatcher dispatcher(vxi11::Service::PortMapper);
    uint8_t buffer[512];
    while (true) {
        sockaddr_storage source{};
        socklen_t source_length = sizeof(source);
        const int received = recvfrom(socket_fd, buffer, sizeof(buffer), 0,
                                      reinterpret_cast<sockaddr *>(&source), &source_length);
        if (received <= 0) continue;
        const std::vector<uint8_t> call(buffer, buffer + received);
        const auto response = dispatcher.dispatch(call);
        sendto(socket_fd, response.data(), response.size(), 0,
               reinterpret_cast<sockaddr *>(&source), source_length);
    }
}

esp_err_t identification_handler(httpd_req_t *request) {
    static constexpr char PAGE[] =
        "<!doctype html><html><head><meta charset=utf-8><title>CII ESP32</title></head>"
        "<body><h1>Common Instrument Interface</h1><dl>"
        "<dt>Manufacturer</dt><dd>OpenAI reference implementation</dd>"
        "<dt>Model</dt><dd>CII-ESP32</dd><dt>SCPI endpoint</dt><dd>TCP port 5025</dd>"
        "<dt>VXI-11</dt><dd>ONC RPC Port Mapper TCP/UDP 111</dd>"
        "<dt>Transport</dt><dd>Ethernet and USB-UART CDC</dd></dl>"
        "<p>LXI-compatible development baseline; not LXI certified.</p></body></html>";
    httpd_resp_set_type(request, "text/html; charset=utf-8");
    return httpd_resp_send(request, PAGE, HTTPD_RESP_USE_STRLEN);
}

void start_http() {
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    httpd_handle_t server = nullptr;
    ESP_ERROR_CHECK(httpd_start(&server, &config));
    httpd_uri_t root{.uri = "/", .method = HTTP_GET, .handler = identification_handler, .user_ctx = nullptr};
    httpd_register_uri_handler(server, &root);
}

void got_ip(void *, esp_event_base_t, int32_t, void *) {
    static bool services_started = false;
    if (services_started) return;
    services_started = true;
    mdns_init();
    mdns_hostname_set("cii-esp32");
    mdns_instance_name_set("Common Instrument Interface");
    mdns_service_add("CII SCPI", "_scpi-raw", "_tcp", SCPI_PORT, nullptr, 0);
    mdns_service_add("CII VXI-11", "_vxi-11", "_tcp", vxi11::CORE_PORT, nullptr, 0);
    mdns_service_add("CII LXI", "_lxi", "_tcp", 80, nullptr, 0);
    start_http();
    xTaskCreate(tcp_server_task, "scpi_tcp", 4096, nullptr, 5, nullptr);
    static const RpcServerConfig portmap_config{vxi11::PORTMAP_PORT, vxi11::Service::PortMapper, "portmap_client"};
    static const RpcServerConfig core_config{vxi11::CORE_PORT, vxi11::Service::Core, "vxi11_client"};
    static const RpcServerConfig async_config{vxi11::ASYNC_PORT, vxi11::Service::Async, "vxi11_abort"};
    xTaskCreate(rpc_server_task, "portmap_tcp", 4096, const_cast<RpcServerConfig *>(&portmap_config), 5, nullptr);
    xTaskCreate(portmap_udp_task, "portmap_udp", 4096, nullptr, 5, nullptr);
    xTaskCreate(rpc_server_task, "vxi11_core", 4096, const_cast<RpcServerConfig *>(&core_config), 5, nullptr);
    xTaskCreate(rpc_server_task, "vxi11_async", 4096, const_cast<RpcServerConfig *>(&async_config), 5, nullptr);
}

void start_ethernet() {
    gpio_config_t intr{};
    intr.pin_bit_mask = 1ULL << PHY_INTERRUPT;
    intr.mode = GPIO_MODE_INPUT;
    intr.pull_up_en = GPIO_PULLUP_DISABLE;
    intr.pull_down_en = GPIO_PULLDOWN_DISABLE;
    intr.intr_type = GPIO_INTR_NEGEDGE;
    ESP_ERROR_CHECK(gpio_config(&intr));

    eth_mac_config_t mac_config = ETH_MAC_DEFAULT_CONFIG();
    eth_phy_config_t phy_config = ETH_PHY_DEFAULT_CONFIG();
    phy_config.phy_addr = 0;
    phy_config.reset_gpio_num = -1;
    eth_esp32_emac_config_t emac_config = ETH_ESP32_EMAC_DEFAULT_CONFIG();
    emac_config.smi_gpio.mdc_num = GPIO_NUM_23;
    emac_config.smi_gpio.mdio_num = GPIO_NUM_18;
    emac_config.clock_config.rmii.clock_mode = EMAC_CLK_EXT_IN;
    emac_config.clock_config.rmii.clock_gpio = EMAC_CLK_IN_GPIO;

    esp_eth_mac_t *mac = esp_eth_mac_new_esp32(&emac_config, &mac_config);
    esp_eth_phy_t *phy = esp_eth_phy_new_ksz80xx(&phy_config);
    if (mac == nullptr || phy == nullptr) abort();
    esp_eth_config_t config = ETH_DEFAULT_CONFIG(mac, phy);
    esp_eth_handle_t handle = nullptr;
    ESP_ERROR_CHECK(esp_eth_driver_install(&config, &handle));
    esp_netif_config_t netif_config = ESP_NETIF_DEFAULT_ETH();
    esp_netif_t *netif = esp_netif_new(&netif_config);
    ESP_ERROR_CHECK(esp_netif_attach(netif, esp_eth_new_netif_glue(handle)));
    ESP_ERROR_CHECK(esp_eth_start(handle));
}
} // namespace

extern "C" void app_main() {
    esp_err_t nvs = nvs_flash_init();
    if (nvs == ESP_ERR_NVS_NO_FREE_PAGES || nvs == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ESP_ERROR_CHECK(nvs_flash_init());
    }
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_ETH_GOT_IP, got_ip, nullptr));
    scpi_mutex = xSemaphoreCreateMutex();

    uart_config_t uart{.baud_rate = 115200, .data_bits = UART_DATA_8_BITS, .parity = UART_PARITY_DISABLE,
                       .stop_bits = UART_STOP_BITS_1, .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
                       .rx_flow_ctrl_thresh = 0, .source_clk = UART_SCLK_DEFAULT, .flags = 0};
    ESP_ERROR_CHECK(uart_driver_install(UART_NUM_0, 1024, 0, 0, nullptr, 0));
    ESP_ERROR_CHECK(uart_param_config(UART_NUM_0, &uart));
    xTaskCreate(uart_task, "scpi_usb", 4096, nullptr, 5, nullptr);
    start_ethernet();
    ESP_LOGI(TAG, "SCPI ready on TCP/5025, VXI-11, and UART0 USB bridge");
}
