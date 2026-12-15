#include "nh_proto.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

static int hexval(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

bool nh_is_hex(const char *s, size_t n)
{
    for (size_t i = 0; i < n; ++i) {
        if (hexval(s[i]) < 0) return false;
    }
    return n > 0;
}

nh_req_status_t nh_req_parse(const char *line, nh_req_t *out)
{
    memset(out, 0, sizeof *out);
    size_t n = strlen(line);
    if (n && line[n - 1] == '\r') --n;
    if (n < 4 || strncmp(line, "@C5 ", 4) != 0) return NH_REQ_NOT_FRAMED;
    const char *p = line + 4;
    size_t rest = n - 4;
    if (rest < 9 || !nh_is_hex(p, 8) || p[8] != ' ') return NH_REQ_BAD_ID;
    memcpy(out->id, p, 8);
    out->id[8] = 0;
    for (int i = 0; i < 8; ++i) out->id[i] = (char)tolower((unsigned char)out->id[i]);
    p += 9;
    rest -= 9;
    if (rest == 0 || rest > NH_CMD_MAX) return NH_REQ_BAD_CMD;
    for (size_t i = 0; i < rest; ++i) {
        unsigned char c = (unsigned char)p[i];
        if (c < 0x20 || c > 0x7e) return NH_REQ_BAD_CMD;
    }
    memcpy(out->cmd, p, rest);
    out->cmd[rest] = 0;
    return NH_REQ_OK;
}

typedef struct {
    char  *dst;
    size_t cap;
    size_t n;
} wbuf_t;

static bool wput(wbuf_t *w, const char *s, size_t len)
{
    if (w->n + len + 1 > w->cap) return false;
    memcpy(w->dst + w->n, s, len);
    w->n += len;
    w->dst[w->n] = 0;
    return true;
}

size_t nh_frame_write(const char *id, const char *body, char *dst, size_t cap)
{
    char begin[32], end[32];
    int bl = snprintf(begin, sizeof begin, "@C5 BEGIN %.8s\n", id);
    int el = snprintf(end, sizeof end, "@C5 END %.8s\n", id);
    static const char trunc[] = "ERR TRUNCATED\n";
    if (cap == 0) return 0;
    dst[0] = 0;
    size_t limit = cap < NH_FRAME_LIMIT ? cap : NH_FRAME_LIMIT;
    /* reserve room for END and the truncation notice */
    size_t reserve = (size_t)el + sizeof(trunc);
    if ((size_t)bl + reserve + 1 > limit) return 0;
    wbuf_t w = {dst, limit - reserve, 0};
    wput(&w, begin, (size_t)bl);
    bool truncated = false;
    char line[NH_LINE_LIMIT + 2];
    const char *p = body ? body : "";
    while (*p) {
        const char *e = strchr(p, '\n');
        size_t len = e ? (size_t)(e - p) : strlen(p);
        size_t in = len;
        if (in && p[in - 1] == '\r') --in;
        size_t k = 0;
        if (in >= 4 && strncmp(p, "@C5 ", 4) == 0) line[k++] = '.';
        for (size_t i = 0; i < in && k < NH_LINE_LIMIT; ++i) {
            unsigned char c = (unsigned char)p[i];
            line[k++] = (c >= 0x20 && c <= 0x7e) ? (char)c : '.';
        }
        line[k++] = '\n';
        if (!wput(&w, line, k)) {
            truncated = true;
            break;
        }
        p = e ? e + 1 : p + len;
    }
    w.cap = limit; /* release the reserve */
    if (truncated) wput(&w, trunc, sizeof(trunc) - 1);
    wput(&w, end, (size_t)el);
    return w.n;
}

void nh_canonical(char *s)
{
    char *r = s, *w = s;
    bool space = true; /* drop leading spaces */
    for (; *r; ++r) {
        char c = *r;
        if (c == ' ' || c == '\t') {
            if (!space) *w++ = ' ';
            space = true;
            continue;
        }
        space = false;
        *w++ = (char)toupper((unsigned char)c);
    }
    if (w > s && w[-1] == ' ') --w;
    *w = 0;
}

int nh_split(char *s, char **argv, int max)
{
    int argc = 0;
    char *p = s;
    while (*p && argc < max) {
        argv[argc++] = p;
        char *sp = strchr(p, ' ');
        if (!sp) break;
        *sp = 0;
        p = sp + 1;
    }
    return argc;
}

bool nh_parse_u32(const char *s, uint32_t *out, uint32_t lo, uint32_t hi)
{
    if (!s || !*s) return false;
    uint64_t v = 0;
    for (const char *p = s; *p; ++p) {
        if (*p < '0' || *p > '9') return false;
        v = v * 10 + (uint64_t)(*p - '0');
        if (v > 0xffffffffull) return false;
    }
    if (v < lo || v > hi) return false;
    *out = (uint32_t)v;
    return true;
}

bool nh_parse_hex16(const char *s, uint16_t *out)
{
    if (!s) return false;
    if ((s[0] == '0') && (s[1] == 'x' || s[1] == 'X')) s += 2;
    size_t n = strlen(s);
    if (n < 1 || n > 4 || !nh_is_hex(s, n)) return false;
    uint32_t v = 0;
    for (size_t i = 0; i < n; ++i) v = (v << 4) | (uint32_t)hexval(s[i]);
    *out = (uint16_t)v;
    return true;
}

bool nh_parse_eui64(const char *s, uint64_t *out)
{
    if (!s) return false;
    if ((s[0] == '0') && (s[1] == 'x' || s[1] == 'X')) s += 2;
    uint64_t v = 0;
    int digits = 0;
    for (const char *p = s; *p; ++p) {
        if (*p == ':') continue;
        int h = hexval(*p);
        if (h < 0 || ++digits > 16) return false;
        v = (v << 4) | (uint64_t)h;
    }
    if (digits != 16) return false;
    *out = v;
    return true;
}

int nh_parse_hex16_list(const char *s, uint16_t *out, int max)
{
    char tok[8];
    int count = 0;
    const char *p = s;
    if (!s || !*s) return -1;
    while (*p) {
        const char *c = strchr(p, ',');
        size_t n = c ? (size_t)(c - p) : strlen(p);
        if (n == 0 || n >= sizeof tok || count >= max) return -1;
        memcpy(tok, p, n);
        tok[n] = 0;
        if (!nh_parse_hex16(tok, &out[count])) return -1;
        ++count;
        if (!c) break;
        p = c + 1;
        if (!*p) return -1;
    }
    return count;
}
