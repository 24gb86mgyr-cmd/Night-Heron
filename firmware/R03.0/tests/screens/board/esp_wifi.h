#pragma once
constexpr int WIFI_STORAGE_RAM=0;
#ifndef ESP_OK
#define ESP_OK 0
#define ESP_FAIL -1
#endif
typedef int esp_err_t;
inline int esp_wifi_set_storage(int){return ESP_OK;}
inline int esp_wifi_scan_stop(){return ESP_OK;}
