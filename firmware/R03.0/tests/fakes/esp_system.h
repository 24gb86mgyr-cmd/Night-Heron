#pragma once
constexpr int ESP_RST_BROWNOUT=9;
inline int resetReason=1;
inline int esp_reset_reason(){return resetReason;}
