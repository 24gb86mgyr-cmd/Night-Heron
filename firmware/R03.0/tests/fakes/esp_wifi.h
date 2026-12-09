#pragma once
constexpr int WIFI_STORAGE_RAM=0, ESP_OK=0;
inline int esp_wifi_set_storage(int){return ESP_OK;}

inline int esp_wifi_scan_stop(){return ESP_OK;}
