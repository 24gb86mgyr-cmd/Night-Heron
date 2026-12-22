#pragma once
#include <cstddef>
#define MALLOC_CAP_INTERNAL 1
#define MALLOC_CAP_8BIT 2
inline size_t heap_caps_get_total_size(unsigned){return 327680;}
inline size_t heap_caps_get_free_size(unsigned){return 151552;}
inline size_t heap_caps_get_minimum_free_size(unsigned){return 118784;}
inline size_t heap_caps_get_largest_free_block(unsigned){return 110592;}
