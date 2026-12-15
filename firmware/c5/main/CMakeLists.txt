idf_component_register(SRCS "app_main.c" "nh_dispatch.c" "nh_server.c" "nh_console.c" "nh_wifi.c"
                            "nh_settings.c" "nh_engine_wexp.c"
                       INCLUDE_DIRS "."
                       REQUIRES nh_core
                       PRIV_REQUIRES nh_zigbee nh_thread bootloader_support esp_wifi esp_netif esp_event esp_timer nvs_flash lwip
                                     esp_driver_uart esp_driver_usb_serial_jtag esp_coex esp_hw_support
                                     esp_system freertos log)
