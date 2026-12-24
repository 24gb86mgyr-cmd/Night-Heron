#include "esp_log.h"
#include "nvs_flash.h"
#include <cstdio>
#include "esp_netif.h"
#include "esp_event.h"
#include "esp_wifi.h"
#include "lvgl.h"
#include "esp_lv_adapter.h"
#include "lvgl_adapter_init.h"
#include "bsp/display.h"

#include "launcher_ui.h"
#include "mqtt_subscriber.h"

extern "C" void app_main(void) {
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ESP_ERROR_CHECK(nvs_flash_init());
    }

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();
    wifi_init_config_t wifi_init = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&wifi_init));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    if (CONFIG_NH_WIFI_SSID[0] != '\0') {
        wifi_config_t wifi_config = {};
        snprintf(reinterpret_cast<char *>(wifi_config.sta.ssid),
                 sizeof(wifi_config.sta.ssid), "%s", CONFIG_NH_WIFI_SSID);
        snprintf(reinterpret_cast<char *>(wifi_config.sta.password),
                 sizeof(wifi_config.sta.password), "%s", CONFIG_NH_WIFI_PASSWORD);
        ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_config));
        ESP_ERROR_CHECK(esp_wifi_start());
        ESP_ERROR_CHECK(esp_wifi_connect());
    }

    bsp_display_config_t cfg = {};
    cfg.hdmi_resolution = BSP_HDMI_RES_NONE;
    cfg.dsi_bus.lane_bit_rate_mbps = BSP_LCD_MIPI_DSI_LANE_BITRATE_MBPS;
    lv_display_t *display = lvgl_adapter_init(&cfg);
    if (display == nullptr) {
        ESP_LOGE("nh-p4", "P4 display initialization failed");
        return;
    }
    bsp_display_backlight_on();
    ESP_ERROR_CHECK(esp_lv_adapter_lock(-1));
    nh::launcher_ui_init();
    esp_lv_adapter_unlock();

    static nh::MqttSubscriber subscriber([](const nh::StatusSnapshot &snapshot) {
        if (esp_lv_adapter_lock(-1) == ESP_OK) {
            nh::launcher_ui_set_status(snapshot);
            esp_lv_adapter_unlock();
        }
    });
    (void)subscriber;
    if (CONFIG_NH_WIFI_SSID[0] != '\0' &&
        CONFIG_NH_MQTT_URI[0] != '\0' &&
        CONFIG_NH_MQTT_PASSWORD[0] != '\0') {
        subscriber.start();
    } else {
        ESP_LOGI("nh-p4", "MQTT unavailable: network or broker credentials are not configured");
    }
}
