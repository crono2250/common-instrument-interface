idf_component_register(SRCS "app_main.cpp" "instrument.cpp" "vxi11.cpp"
                       INCLUDE_DIRS "."
                       REQUIRES esp_eth esp_event esp_http_server esp_netif mdns nvs_flash driver)
