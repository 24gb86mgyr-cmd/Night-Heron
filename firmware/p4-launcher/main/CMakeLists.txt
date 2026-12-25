idf_component_register(
    SRCS
        "app_main.cpp"
        "status_model.cpp"
        "mqtt_subscriber.cpp"
        "launcher_ui.cpp"
        "module_model.cpp"
        "lvgl_adapter_init.c"
    INCLUDE_DIRS "."
    PRIV_REQUIRES mqtt json nvs_flash lvgl esp_wifi esp_netif esp_event mbedtls
)
