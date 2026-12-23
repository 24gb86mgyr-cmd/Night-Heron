#pragma once
typedef int esp_err_t;
#ifndef ESP_OK
#define ESP_OK 0
#endif
inline esp_err_t nvs_flash_erase(){return 0;}
