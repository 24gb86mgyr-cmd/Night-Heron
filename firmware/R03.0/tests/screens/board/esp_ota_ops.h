#pragma once
#include "esp_partition.h"
struct esp_app_desc_t{char version[32]="sim",project_name[32]="nh",time[16]="",date[16]="",idf_ver[32]="";uint8_t app_elf_sha256[32]{};};
inline const esp_partition_t* esp_ota_get_running_partition(){static esp_partition_t p;return &p;}
inline const esp_app_desc_t* esp_app_get_description(){static esp_app_desc_t d;return &d;}
inline const esp_app_desc_t* esp_ota_get_app_description(){return esp_app_get_description();}
inline int esp_app_get_elf_sha256(char* d,size_t n){snprintf(d,n,"0123456789abcdef");return 16;}
inline int esp_ota_get_app_elf_sha256(char* d,size_t n){return esp_app_get_elf_sha256(d,n);}
inline int esp_partition_get_sha256(const esp_partition_t*,uint8_t* d){memset(d,0xab,32);return 0;}
