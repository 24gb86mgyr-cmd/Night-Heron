#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
inline unsigned esp_random(){static unsigned s=0x1a2b3c4d;s=s*1664525u+1013904223u;return s;}
inline void esp_fill_random(void* p,size_t n){memset(p,0x5a,n);}
