#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace vxi11 {

constexpr uint32_t PORTMAP_PROGRAM = 100000;
constexpr uint32_t PORTMAP_VERSION = 2;
constexpr uint32_t DEVICE_CORE_PROGRAM = 0x0607AF;
constexpr uint32_t DEVICE_ASYNC_PROGRAM = 0x0607B0;
constexpr uint32_t DEVICE_VERSION = 1;

constexpr uint16_t PORTMAP_PORT = 111;
constexpr uint16_t CORE_PORT = 4000;
constexpr uint16_t ASYNC_PORT = 4001;

enum class Service { PortMapper, Core, Async };

class RpcRecordStream {
public:
    bool feed(const uint8_t *data, size_t size);
    bool pop(std::vector<uint8_t> &record);
    bool valid() const { return valid_; }

private:
    std::vector<uint8_t> input_;
    std::vector<uint8_t> current_;
    std::vector<std::vector<uint8_t>> ready_;
    bool valid_ = true;
};

std::vector<uint8_t> frame_record(const std::vector<uint8_t> &record);

class RpcDispatcher {
public:
    using Execute = std::function<std::string(const std::string &)>;

    RpcDispatcher(Service service, Execute execute = {});
    std::vector<uint8_t> dispatch(const std::vector<uint8_t> &call);

private:
    Service service_;
    Execute execute_;
    uint32_t link_id_ = 0;
    bool locked_ = false;
    std::string write_buffer_;
    std::string read_buffer_;

    std::vector<uint8_t> dispatch_portmap(uint32_t xid, uint32_t procedure,
                                          const std::vector<uint8_t> &call, size_t offset);
    std::vector<uint8_t> dispatch_core(uint32_t xid, uint32_t procedure,
                                      const std::vector<uint8_t> &call, size_t offset);
    std::vector<uint8_t> dispatch_async(uint32_t xid, uint32_t procedure,
                                       const std::vector<uint8_t> &call, size_t offset);
};

} // namespace vxi11
