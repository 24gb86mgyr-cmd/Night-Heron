#include "nh_json.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

static void put(nh_json_t *j, const char *s, size_t n)
{
    if (j->overflow) {
        return;
    }
    /* keep room for the closing brace and NUL */
    if (j->n + n + 2 > j->cap) {
        j->overflow = true;
        return;
    }
    memcpy(j->b + j->n, s, n);
    j->n += n;
    j->b[j->n] = 0;
}

static void puts_(nh_json_t *j, const char *s)
{
    put(j, s, strlen(s));
}

static void key(nh_json_t *j, const char *k)
{
    if (!j->first) {
        put(j, ",", 1);
    }
    j->first = false;
    put(j, "\"", 1);
    puts_(j, k);
    put(j, "\":", 2);
}

void nh_json_begin(nh_json_t *j, char *buf, size_t cap)
{
    j->b = buf;
    j->cap = cap;
    j->n = 0;
    j->first = true;
    j->overflow = cap < 3;
    if (cap) {
        buf[0] = 0;
    }
    put(j, "{", 1);
}

void nh_json_str(nh_json_t *j, const char *k, const char *v)
{
    key(j, k);
    put(j, "\"", 1);
    if (!v) {
        v = "";
    }
    for (const unsigned char *p = (const unsigned char *)v; *p; ++p) {
        char esc[8];
        if (*p == '"' || *p == '\\') {
            esc[0] = '\\';
            esc[1] = (char)*p;
            put(j, esc, 2);
        } else if (*p < 0x20 || *p > 0x7e || *p == '<' || *p == '>') {
            /* '<' and '>' are escaped so radio-supplied text can never form the
             * Cardputer's "NH> " prompt (or markup) inside a record. */
            int n = snprintf(esc, sizeof esc, "\\u%04x", (unsigned)*p);
            put(j, esc, (size_t)n);
        } else {
            put(j, (const char *)p, 1);
        }
    }
    put(j, "\"", 1);
}

void nh_json_int(nh_json_t *j, const char *k, long long v)
{
    char t[24];
    int n = snprintf(t, sizeof t, "%lld", v);
    key(j, k);
    put(j, t, (size_t)n);
}

void nh_json_uint(nh_json_t *j, const char *k, unsigned long long v)
{
    char t[24];
    int n = snprintf(t, sizeof t, "%llu", v);
    key(j, k);
    put(j, t, (size_t)n);
}

void nh_json_bool(nh_json_t *j, const char *k, bool v)
{
    key(j, k);
    puts_(j, v ? "true" : "false");
}

void nh_json_null(nh_json_t *j, const char *k)
{
    key(j, k);
    puts_(j, "null");
}

void nh_json_hex(nh_json_t *j, const char *k, unsigned long long v, int digits)
{
    char t[24];
    if (digits < 1 || digits > 16) {
        digits = 4;
    }
    int n = snprintf(t, sizeof t, "\"0x%0*llx\"", digits, v);
    key(j, k);
    put(j, t, (size_t)n);
}

bool nh_json_end(nh_json_t *j)
{
    if (j->n + 2 <= j->cap) {
        j->b[j->n++] = '}';
        j->b[j->n] = 0;
    } else {
        j->overflow = true;
    }
    return !j->overflow;
}
