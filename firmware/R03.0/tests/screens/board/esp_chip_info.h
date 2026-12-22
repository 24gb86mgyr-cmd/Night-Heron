#pragma once
struct esp_chip_info_t{int model,features,revision,cores;};inline void esp_chip_info(esp_chip_info_t* i){*i={9,0,2,2};}
