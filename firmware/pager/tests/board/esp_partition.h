#pragma once
#include <cstdint>
#define ESP_PARTITION_TYPE_APP 0
#define ESP_PARTITION_SUBTYPE_ANY 0xff
struct esp_partition_t{uint32_t address,size;char label[17];int type,subtype;bool program;};
extern esp_partition_t simApps[2];extern unsigned simAppCount;
typedef const esp_partition_t* esp_partition_iterator_t;
inline esp_partition_iterator_t esp_partition_find(int,int,const char*){return simAppCount?simApps:nullptr;}
inline esp_partition_iterator_t esp_partition_next(esp_partition_iterator_t i){return i+1<simApps+simAppCount?i+1:nullptr;}
inline const esp_partition_t* esp_partition_get(esp_partition_iterator_t i){return i;}
