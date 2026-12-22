#pragma once
#include <cstdint>
struct esp_partition_t{uint32_t address=0x10000,size=0x600000;char label[17]="app0";int type=0,subtype=0;};
