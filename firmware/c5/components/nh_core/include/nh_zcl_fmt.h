/*
 * Night Heron SENTINEL mesh firmware - ZCL typed value rendering.
 * Renders an attribute value exactly as received (ZCL wire encoding,
 * little-endian, strings length-prefixed). Nothing is scaled or guessed:
 * a temperature of 2150 stays 2150 (the cluster defines the unit).
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Size in bytes of a value of `type` starting at `v` (with `avail` readable
 * bytes), or -1 if unknown/truncated. */
int nh_zcl_value_size(uint8_t type, const uint8_t *v, size_t avail);
/* Writes a printable rendering into out and the raw bytes as hex into raw
 * (both may be truncated with "..."). Returns false for unknown types, in
 * which case only raw is meaningful. */
bool nh_zcl_format(uint8_t type, const uint8_t *v, size_t avail, char *out, size_t out_cap, char *raw,
                   size_t raw_cap);
const char *nh_zcl_type_name(uint8_t type);

#ifdef __cplusplus
}
#endif
