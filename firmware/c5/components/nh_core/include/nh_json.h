/*
 * Night Heron SENTINEL mesh firmware - flat, single-line JSON records.
 *
 * Every NH-MESH record is one compact JSON object on one line, flat (no nested
 * objects or arrays) so the Cardputer can parse it with a few hundred bytes of
 * code. Lists are encoded as comma-separated strings. Only printable ASCII is
 * emitted; strings are escaped.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define NH_JSON_LINE_MAX 480 /* < 512-character displayed-line cap on PHOSPHOR */

typedef struct {
    char  *b;
    size_t cap;
    size_t n;
    bool   first;
    bool   overflow;
} nh_json_t;

void nh_json_begin(nh_json_t *j, char *buf, size_t cap);
void nh_json_str(nh_json_t *j, const char *key, const char *value);
void nh_json_int(nh_json_t *j, const char *key, long long value);
void nh_json_uint(nh_json_t *j, const char *key, unsigned long long value);
void nh_json_bool(nh_json_t *j, const char *key, bool value);
void nh_json_null(nh_json_t *j, const char *key);
/* "0x1a2b" style lowercase hex string of the given width (2, 4, 8 or 16 digits). */
void nh_json_hex(nh_json_t *j, const char *key, unsigned long long value, int digits);
/* Finishes the object; returns false if anything was dropped. */
bool nh_json_end(nh_json_t *j);

#ifdef __cplusplus
}
#endif
