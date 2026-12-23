#pragma once
#include "esp_partition.h"
#define ESP_OK 0
struct esp_app_desc_t{char version[32];};
extern const esp_partition_t* simBoot;extern bool simConfirmed;
inline const esp_partition_t* esp_ota_get_running_partition(){return &simApps[0];}
inline int esp_ota_get_partition_description(const esp_partition_t* p,esp_app_desc_t*){return p->program?0:1;}
inline int esp_ota_set_boot_partition(const esp_partition_t* p){simBoot=p;return 0;}
inline int esp_ota_mark_app_valid_cancel_rollback(){simConfirmed=true;return 0;}
