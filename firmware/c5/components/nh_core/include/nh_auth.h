/*
 * Night Heron SENTINEL mesh firmware - authenticated mutation requests.
 *
 * TCP 2323 stays read-only for legacy clients. A mutating mesh operation
 * (form, permit-join, leave, device control, report configuration) is accepted
 * over TCP only as
 *
 *     MESH X <counter> <mac16> <operation ...>
 *
 * where mac16 is the first 8 bytes (16 lowercase hex digits) of
 *
 *     HMAC-SHA256(key, "NHM1|" + boot_id_hex8 + "|" + counter + "|" + canonical_operation)
 *
 * The 32-byte key is provisioned locally over USB on both the C5 and the
 * Cardputer and is never returned by any command. The boot id is random per C5
 * boot and is reported in every MESH response header, so a captured request
 * cannot be replayed after a reboot; within a boot the counter must strictly
 * increase. Five bad MACs lock the verb for 60 seconds. This authenticates the
 * request; replies are not authenticated and never carry secrets.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint32_t h[8];
    uint64_t bits;
    uint8_t  block[64];
    size_t   used;
} nh_sha256_t;

void nh_sha256_init(nh_sha256_t *c);
void nh_sha256_update(nh_sha256_t *c, const void *data, size_t n);
void nh_sha256_final(nh_sha256_t *c, uint8_t out[32]);
void nh_hmac_sha256(const uint8_t *key, size_t key_len, const void *msg, size_t msg_len, uint8_t out[32]);

#define NH_AUTH_KEY_LEN   32
#define NH_AUTH_MAC_HEX   16
#define NH_AUTH_MAX_FAILS 5
#define NH_AUTH_LOCK_MS   60000u

typedef enum {
    NH_AUTH_OK = 0,
    NH_AUTH_NO_KEY,
    NH_AUTH_BAD_FORMAT,
    NH_AUTH_REPLAY,
    NH_AUTH_BAD_MAC,
    NH_AUTH_LOCKED,
} nh_auth_result_t;

typedef struct {
    uint8_t  key[NH_AUTH_KEY_LEN];
    bool     have_key;
    uint32_t boot;      /* random per boot, reported as 8 hex digits */
    uint32_t last_ctr;  /* highest accepted counter in this boot */
    uint8_t  fails;
    uint32_t lock_until;
    bool     locked;
} nh_auth_t;

/* Computes the 16-hex-digit MAC for a canonical operation string. */
void nh_auth_mac(const uint8_t key[NH_AUTH_KEY_LEN], uint32_t boot, uint32_t ctr, const char *canonical_op,
                 char out_hex[NH_AUTH_MAC_HEX + 1]);
/* Verifies a request. canonical_op must already be canonical (nh_canonical). */
nh_auth_result_t nh_auth_check(nh_auth_t *a, const char *ctr_text, const char *mac_hex, const char *canonical_op,
                               uint32_t now_ms);
const char *nh_auth_result_name(nh_auth_result_t r);
/* Short public fingerprint of the key: first 4 bytes of SHA-256("NHK1"||key), hex. */
void nh_auth_fingerprint(const uint8_t key[NH_AUTH_KEY_LEN], char out_hex[9]);
/* Constant-time comparison of equal-length buffers. */
bool nh_ct_equal(const void *a, const void *b, size_t n);
bool nh_hex_to_bytes(const char *hex, uint8_t *out, size_t n);

#ifdef __cplusplus
}
#endif
