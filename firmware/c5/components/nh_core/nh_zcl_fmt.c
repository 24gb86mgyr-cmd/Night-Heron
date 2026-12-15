#include "nh_zcl_fmt.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

static uint64_t le(const uint8_t *v, int n)
{
    uint64_t x = 0;
    for (int i = n - 1; i >= 0; --i) x = (x << 8) | v[i];
    return x;
}

static int fixed_size(uint8_t t)
{
    if (t == 0x00) return 0;                               /* no data */
    if (t >= 0x08 && t <= 0x0f) return t - 0x07;          /* data8..data64 */
    if (t == 0x10) return 1;                               /* bool */
    if (t >= 0x18 && t <= 0x1f) return t - 0x17;          /* map8..map64 */
    if (t >= 0x20 && t <= 0x27) return t - 0x1f;          /* uint8..uint64 */
    if (t >= 0x28 && t <= 0x2f) return t - 0x27;          /* int8..int64 */
    if (t == 0x30) return 1;                               /* enum8 */
    if (t == 0x31) return 2;                               /* enum16 */
    if (t == 0x38) return 2;                               /* semi */
    if (t == 0x39) return 4;                               /* single */
    if (t == 0x3a) return 8;                               /* double */
    if (t == 0xe0 || t == 0xe1 || t == 0xe2) return 4;    /* tod, date, utc */
    if (t == 0xe8 || t == 0xe9) return 2;                  /* cluster id, attribute id */
    if (t == 0xea) return 4;                               /* bacnet oid */
    if (t == 0xf0) return 8;                               /* eui64 */
    if (t == 0xf1) return 16;                              /* key128 */
    return -1;
}

int nh_zcl_value_size(uint8_t t, const uint8_t *v, size_t avail)
{
    int f = fixed_size(t);
    if (f >= 0) return (size_t)f <= avail ? f : -1;
    if (t == 0x41 || t == 0x42) { /* octet / char string, 1-byte length */
        if (avail < 1) return -1;
        size_t n = v[0] == 0xff ? 0 : v[0];
        return 1 + n <= avail ? (int)(1 + n) : -1;
    }
    if (t == 0x43 || t == 0x44) { /* long strings, 2-byte length */
        if (avail < 2) return -1;
        size_t n = (size_t)le(v, 2);
        if (n == 0xffff) n = 0;
        return 2 + n <= avail ? (int)(2 + n) : -1;
    }
    return -1;
}

static void hex(const uint8_t *v, size_t n, char *out, size_t cap)
{
    size_t k = 0;
    if (!cap) return;
    out[0] = 0;
    for (size_t i = 0; i < n; ++i) {
        if (k + 3 > cap) {
            if (cap >= 4) memcpy(out + cap - 4, "...", 4);
            return;
        }
        snprintf(out + k, cap - k, "%02x", v[i]);
        k += 2;
    }
}

static void text(const uint8_t *v, size_t n, char *out, size_t cap)
{
    size_t k = 0;
    if (!cap) return;
    for (size_t i = 0; i < n && k + 1 < cap; ++i) out[k++] = (v[i] >= 0x20 && v[i] <= 0x7e) ? (char)v[i] : '.';
    out[k] = 0;
    if (n >= cap && cap >= 4) memcpy(out + cap - 4, "...", 4);
}

bool nh_zcl_format(uint8_t t, const uint8_t *v, size_t avail, char *out, size_t cap, char *raw, size_t raw_cap)
{
    if (cap) out[0] = 0;
    if (raw_cap) raw[0] = 0;
    int size = nh_zcl_value_size(t, v, avail);
    if (size < 0) {
        hex(v, avail, raw, raw_cap);
        snprintf(out, cap, "?");
        return false;
    }
    hex(v, (size_t)size, raw, raw_cap);
    int f = fixed_size(t);
    if (t == 0x00) {
        snprintf(out, cap, "null");
    } else if (t == 0x10) {
        snprintf(out, cap, v[0] == 0 ? "false" : v[0] == 1 ? "true" : "invalid");
    } else if ((t >= 0x08 && t <= 0x0f) || (t >= 0x18 && t <= 0x1f) || t == 0x30 || t == 0x31 || t == 0xe8 ||
               t == 0xe9 || t == 0xea) {
        snprintf(out, cap, "0x%0*" PRIx64, f * 2, le(v, f));
    } else if (t >= 0x20 && t <= 0x27) {
        snprintf(out, cap, "%" PRIu64, le(v, f));
    } else if (t >= 0x28 && t <= 0x2f) {
        uint64_t x = le(v, f);
        int shift = 64 - 8 * f;
        int64_t s = (int64_t)(x << shift) >> shift;
        snprintf(out, cap, "%" PRId64, s);
    } else if (t == 0x39) {
        float x;
        uint32_t u = (uint32_t)le(v, 4);
        memcpy(&x, &u, 4);
        snprintf(out, cap, "%g", (double)x);
    } else if (t == 0x3a) {
        double x;
        uint64_t u = le(v, 8);
        memcpy(&x, &u, 8);
        snprintf(out, cap, "%g", x);
    } else if (t == 0x38) {
        snprintf(out, cap, "semi:0x%04" PRIx64, le(v, 2));
    } else if (t == 0xe2) {
        snprintf(out, cap, "%" PRIu64, le(v, 4)); /* seconds since 2000-01-01 */
    } else if (t == 0xe0) {
        snprintf(out, cap, "%02u:%02u:%02u.%02u", v[0], v[1], v[2], v[3]);
    } else if (t == 0xe1) {
        snprintf(out, cap, "%u-%02u-%02u/%u", 1900u + v[0], v[1], v[2], v[3]);
    } else if (t == 0xf0) {
        snprintf(out, cap, "%016" PRIx64, le(v, 8));
    } else if (t == 0xf1) {
        snprintf(out, cap, "<key128 withheld>");
        if (raw_cap) raw[0] = 0; /* never echo key material */
    } else if (t == 0x42) {
        text(v + 1, (size_t)size - 1, out, cap);
    } else if (t == 0x44) {
        text(v + 2, (size_t)size - 2, out, cap);
    } else if (t == 0x41) {
        hex(v + 1, (size_t)size - 1, out, cap);
    } else if (t == 0x43) {
        hex(v + 2, (size_t)size - 2, out, cap);
    } else {
        snprintf(out, cap, "?");
        return false;
    }
    return true;
}

const char *nh_zcl_type_name(uint8_t t)
{
    if (t == 0x10) return "bool";
    if (t >= 0x08 && t <= 0x0f) return "data";
    if (t >= 0x18 && t <= 0x1f) return "map";
    if (t >= 0x20 && t <= 0x27) return "uint";
    if (t >= 0x28 && t <= 0x2f) return "int";
    if (t == 0x30 || t == 0x31) return "enum";
    if (t == 0x38 || t == 0x39 || t == 0x3a) return "float";
    if (t == 0x41 || t == 0x43) return "octstr";
    if (t == 0x42 || t == 0x44) return "string";
    if (t == 0xe0) return "tod";
    if (t == 0xe1) return "date";
    if (t == 0xe2) return "utc";
    if (t == 0xf0) return "eui64";
    if (t == 0xf1) return "key";
    return "other";
}
