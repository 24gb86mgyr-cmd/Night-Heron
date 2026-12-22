#pragma once
#include <cstdint>
extern uint32_t simNow;inline int64_t esp_timer_get_time(){return int64_t(simNow)*1000;}
