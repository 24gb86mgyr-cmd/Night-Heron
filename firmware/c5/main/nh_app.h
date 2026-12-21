/*
 * Night Heron SENTINEL mesh firmware - shared application context.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "nh_auth.h"
#include "nh_jobs.h"
#include "nh_text.h"
#include "sdkconfig.h"

#ifdef __cplusplus
extern "C" {
#endif

#if CONFIG_NH_PROFILE_ZIGBEE
#define NH_PROFILE_NAME "zigbee"
#define NH_MESH_PROFILE 1
#elif CONFIG_NH_PROFILE_THREAD
#define NH_PROFILE_NAME "thread"
#define NH_MESH_PROFILE 1
#else
#define NH_PROFILE_NAME "wexp"
#define NH_MESH_PROFILE 0
#endif

#define NH_FW_ID CONFIG_NH_FW_VERSION "-mesh-" NH_PROFILE_NAME
#define NH_RESP_MAX 8192

typedef struct {
    SemaphoreHandle_t mx;     /* guards jobs, gov, auth, seq */
    nh_jobs_t         jobs;
    nh_gov_t          gov;
    nh_auth_t         auth;
    uint32_t          boot;   /* random per boot */
    uint32_t          seq;    /* monotonically increasing response sequence */
    uint32_t          tcp_requests, tcp_rejects, console_requests;
} nh_app_t;

extern nh_app_t g_nh;

uint32_t nh_now_ms(void);
void nh_lock(void);
void nh_unlock(void);
void *nh_job_alloc(size_t n);
void nh_job_release(void *p);

/* ---- radio engine interface (implemented per profile) -------------------- */

typedef struct {
    const char *proto;    /* "zb", "th" or NULL (wexp) */
    const char *features; /* space separated capability tokens, runtime facts */
    /* Writes the protocol state record(s). Never blocks on the radio. */
    void (*state)(nh_out_t *out);
    /* Legacy "ZB STATUS" key=value text. */
    void (*legacy_status)(nh_out_t *out);
    /* Starts a read-only job (argv excludes "MESH START"). */
    nh_code_t (*start)(int argc, char **argv, uint32_t *job, char *detail, size_t dl);
    /* Performs an authorized mutation (argv excludes "MESH X <ctr> <mac>"). May
     * complete immediately (records in out) or start a job (*job != 0). */
    nh_code_t (*mutate)(int argc, char **argv, uint32_t *job, nh_out_t *out, char *detail, size_t dl);
    /* Snapshot tables: argv excludes "MESH" (e.g. {"ZB","DEVICES","1"}). */
    nh_code_t (*list)(int argc, char **argv, nh_out_t *out, char *detail, size_t dl);
    /* Optional: called under the app lock, must never call the SDK or take
     * another lock. True retains the governor until the completion callback. */
    bool (*radio_pending_locked)(uint32_t job);
    /* Called with the app lock NOT held when a job is cancelled or times out. */
    void (*abort)(uint32_t job);
    /* Legacy synchronous "ZB SCAN" text. */
    void (*legacy_scan)(nh_out_t *out);
    /* Thread-specific local-only commands such as dataset provisioning. */
    bool (*local)(int argc, char **argv, nh_out_t *out);
} nh_engine_t;

extern const nh_engine_t *nh_engine;

void nh_engine_init(void);  /* starts the profile's radio stack */

/* ---- services ------------------------------------------------------------ */

typedef struct {
    bool local;      /* USB console: physical access is the authorization */
    const char *via; /* "tcp" | "uart" | "usb" */
} nh_ctx_t;

/* Executes one command and writes the response body (no frame) into out. */
void nh_dispatch(const char *cmd, nh_out_t *out, const nh_ctx_t *ctx);

void nh_server_start(void);
void nh_console_start(void);

/* Wi-Fi station */
void nh_wifi_start(bool coexist);
bool nh_wifi_connected(void);
void nh_wifi_status_text(nh_out_t *out);
void nh_wifi_status_record(nh_out_t *out);
/* Blocking scan for the legacy WIFI SCAN24/SCAN5 text (wexp profile only). */
nh_code_t nh_wifi_scan_text(bool five_ghz, nh_out_t *out);
void nh_wifi_reconfigure(void);
const char *nh_wifi_ip(void);

#ifdef __cplusplus
}
#endif
