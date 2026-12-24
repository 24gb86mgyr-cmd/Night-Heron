idf_component_register(
    SRCS
        "app_main.cpp"
        "status_model.cpp"
        "mqtt_subscriber.cpp"
        "launcher_ui.cpp"
        "lvgl_adapter_init.c"
    INCLUDE_DIRS "."
    PRIV_REQUIRES mqtt json esp_wifi esp_netif nvs_flash esp_event lwip lvgl
)
