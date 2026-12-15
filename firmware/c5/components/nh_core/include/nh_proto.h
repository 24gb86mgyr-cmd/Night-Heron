/*
 * Night Heron SENTINEL mesh firmware - WEXP one-shot framing (server side).
 *
 * Wire format is the existing WEXP contract, unchanged for legacy clients:
 *
 *   request :  @C5 <8 hex id> <1-115 printable ASCII command>\n
 *   reply   :  @C5 BEGIN <id>\n  <body lines>  @C5 END <id>\n
 *
 * The reply frame is capped at 64 KiB, individual body lines at 512
 * characters, and no body line may begin with "@C5 " (a client treats that as
 * a framing error). A completed frame says nothing about operation success.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define NH_CMD_MAX         115u
#define NH_REQ_LINE_MAX    (4u + 8u + 1u + NH_CMD_MAX + 2u)
#define NH_FRAME_LIMIT     65536u
#define NH_LINE_LIMIT      512u
#define NH_ARGV_MAX        12

typedef struct {
    char id[9];
    char cmd[NH_CMD_MAX + 1];
} nh_req_t;

typedef enum {
    NH_REQ_OK = 0,
    NH_REQ_NOT_FRAMED,  /* line does not start with "@C5 " */
    NH_REQ_BAD_ID,      /* id is not exactly eight hex digits */
    NH_REQ_BAD_CMD,     /* command empty, too long, or non-printable */
} nh_req_status_t;

/* Parses one request line (newline already removed; a trailing CR is tolerated). */
nh_req_status_t nh_req_parse(const char *line, nh_req_t *out);

/* Writes a complete reply frame for `body` (lines separated by '\n') into dst.
 * Body lines are sanitized: non-printable bytes become '.', lines longer than
 * NH_LINE_LIMIT are cut, and a line starting with "@C5 " is prefixed with '.'.
 * If the body does not fit the frame limit or `cap`, it is truncated at a line
 * boundary and a final "ERR TRUNCATED" line is emitted. Returns bytes written. */
size_t nh_frame_write(const char *id, const char *body, char *dst, size_t cap);

/* In-place: collapses runs of spaces, trims, uppercases ASCII letters.
 * Used for verb matching and for the canonical form covered by the MAC. */
void nh_canonical(char *s);

/* Splits on single spaces (call nh_canonical first). Returns argc. */
int nh_split(char *s, char **argv, int max);

bool nh_parse_u32(const char *s, uint32_t *out, uint32_t lo, uint32_t hi);
/* "0x1A2B", "1A2B" -> 16 bit. At most 4 hex digits. */
bool nh_parse_hex16(const char *s, uint16_t *out);
/* 16 hex digits, optional 0x prefix, optional ':' separators. */
bool nh_parse_eui64(const char *s, uint64_t *out);
/* Comma separated list of 16-bit hex values (e.g. "0000,0004,0005"). */
int nh_parse_hex16_list(const char *s, uint16_t *out, int max);
bool nh_is_hex(const char *s, size_t n);

#ifdef __cplusplus
}
#endif
