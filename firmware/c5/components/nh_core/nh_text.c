#include "nh_text.h"

#include <stdio.h>
#include <string.h>

void nh_out_init(nh_out_t *o, char *buf, size_t cap)
{
    o->buf = buf;
    o->cap = cap;
    o->len = 0;
    o->truncated = false;
    if (buf && cap) {
        buf[0] = 0;
    }
}

void nh_out_reset(nh_out_t *o)
{
    o->len = 0;
    o->truncated = false;
    if (o->buf && o->cap) {
        o->buf[0] = 0;
    }
}

size_t nh_out_remaining(const nh_out_t *o)
{
    if (!o->buf || o->cap == 0 || o->len + 1 >= o->cap) {
        return 0;
    }
    return o->cap - o->len - 1;
}

bool nh_out_line(nh_out_t *o, const char *line)
{
    size_t n = strlen(line);
    if (!o->buf || n + 1 > nh_out_remaining(o)) {
        o->truncated = true;
        return false;
    }
    memcpy(o->buf + o->len, line, n);
    o->len += n;
    o->buf[o->len++] = '\n';
    o->buf[o->len] = 0;
    return true;
}

bool nh_out_vlinef(nh_out_t *o, const char *fmt, va_list ap)
{
    size_t room = nh_out_remaining(o);
    if (!o->buf || room < 2) {
        o->truncated = true;
        return false;
    }
    int n = vsnprintf(o->buf + o->len, room + 1, fmt, ap);
    if (n < 0 || (size_t)n + 1 > room) {
        o->buf[o->len] = 0; /* roll back the partial line */
        o->truncated = true;
        return false;
    }
    o->len += (size_t)n;
    o->buf[o->len++] = '\n';
    o->buf[o->len] = 0;
    return true;
}

bool nh_out_linef(nh_out_t *o, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    bool ok = nh_out_vlinef(o, fmt, ap);
    va_end(ap);
    return ok;
}
