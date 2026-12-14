/*
 * Night Heron SENTINEL mesh firmware - bounded text output.
 * Portable C (no ESP-IDF dependency) so it is exercised by host tests.
 */
#pragma once
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* A bounded, always NUL-terminated text accumulator. Writes past the
 * capacity are dropped and latch `truncated`; existing content is never
 * corrupted, and a partially written line is rolled back so a consumer
 * never sees half a record. */
typedef struct {
    char  *buf;
    size_t cap;
    size_t len;
    bool   truncated;
} nh_out_t;

void nh_out_init(nh_out_t *o, char *buf, size_t cap);
void nh_out_reset(nh_out_t *o);
/* Append one complete line (a trailing newline is added). Returns false and
 * leaves the buffer unchanged if the whole line does not fit. */
bool nh_out_line(nh_out_t *o, const char *line);
/* printf a complete line (newline added). Same all-or-nothing rule. */
bool nh_out_linef(nh_out_t *o, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
bool nh_out_vlinef(nh_out_t *o, const char *fmt, va_list ap);
size_t nh_out_remaining(const nh_out_t *o);

#ifdef __cplusplus
}
#endif
