/*
 * Night Heron SENTINEL mesh firmware - bounded asynchronous jobs and the
 * application radio governor.
 *
 * MESH START returns a job token ("<boot>-<id>") immediately; MESH POLL and
 * MESH PAGE return bounded results; MESH CANCEL requests cancellation. Jobs
 * carry the boot id so a token from a previous boot is rejected as stale
 * rather than silently matching a new job. Records are complete JSON lines
 * appended by the radio engine's callbacks; nothing is synthesized here.
 *
 * Not thread-safe by itself: the owning engine serializes access.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    NH_CODE_OK = 0,
    NH_CODE_BUSY,
    NH_CODE_UNSUPPORTED,
    NH_CODE_TIMEOUT,
    NH_CODE_INVALID,
    NH_CODE_DENIED,
    NH_CODE_RADIO_FAULT,
    NH_CODE_PARTIAL,
    NH_CODE_ERROR,
} nh_code_t;

const char *nh_code_name(nh_code_t c);

/* ---- governor ------------------------------------------------------------ */

typedef enum {
    NH_GOV_BOOT = 0,
    NH_GOV_READY,
    NH_GOV_RUNNING,
    NH_GOV_STOPPING,
    NH_GOV_FAULT,
    NH_GOV_RECOVERY,
} nh_gov_state_t;

typedef enum {
    NH_OWNER_NONE = 0,
    NH_OWNER_WIFI_DIAG,
    NH_OWNER_ZIGBEE,
    NH_OWNER_THREAD,
} nh_owner_t;

#define NH_OWNER_BIT(o) (1u << (unsigned)(o))

typedef struct {
    nh_gov_state_t state;
    nh_owner_t     owner;
    uint32_t       job;      /* job id holding the radio, 0 if none */
    uint8_t        allowed;  /* NH_OWNER_BIT mask permitted by this firmware profile */
    uint32_t       since;    /* ms timestamp of the last transition */
    uint32_t       admits;
    uint32_t       denials;
    char           fault[48];
} nh_gov_t;

void nh_gov_init(nh_gov_t *g, uint8_t allowed_mask, uint32_t now);
void nh_gov_ready(nh_gov_t *g, uint32_t now);                 /* BOOT|RECOVERY -> READY */
nh_code_t nh_gov_admit(nh_gov_t *g, nh_owner_t owner, uint32_t job, uint32_t now);
void nh_gov_stopping(nh_gov_t *g, uint32_t job, uint32_t now); /* RUNNING -> STOPPING */
void nh_gov_release(nh_gov_t *g, uint32_t job, uint32_t now);  /* RUNNING|STOPPING -> READY */
/* A terminal client job does not prove the asynchronous SDK operation finished. */
void nh_gov_job_finished(nh_gov_t *g, uint32_t job, bool sdk_pending, uint32_t now);
void nh_gov_fault(nh_gov_t *g, const char *why, uint32_t now); /* any -> FAULT */
void nh_gov_recover(nh_gov_t *g, uint32_t now);                /* FAULT -> RECOVERY */
const char *nh_gov_state_name(nh_gov_state_t s);
const char *nh_owner_name(nh_owner_t o);

/* ---- jobs ---------------------------------------------------------------- */

#define NH_JOB_MAX        6
#define NH_JOB_REC_MAX    48
#define NH_JOB_BUF        12288u
#define NH_JOB_EXPIRE_MS  600000u /* finished jobs are retained 10 minutes */
#define NH_JOB_PAGE_RECS  8
#define NH_JOB_PAGE_BYTES 3000u   /* keeps a page inside PHOSPHOR's 4 KiB frame buffer */

typedef enum {
    NH_JOB_FREE = 0,
    NH_JOB_RUNNING,
    NH_JOB_DONE,
    NH_JOB_FAILED,
    NH_JOB_CANCELLED,
} nh_job_state_t;

typedef struct {
    uint32_t       id;
    char           op[20];     /* e.g. "zb.scan" */
    char           args[56];   /* canonical argument text, informational */
    nh_job_state_t state;
    nh_code_t      code;
    nh_owner_t     owner;
    bool           mutation;
    bool           cancel;     /* cancellation requested */
    char           detail[64];
    uint32_t       created, finished, deadline;
    uint16_t       nrec;
    uint16_t       off[NH_JOB_REC_MAX];
    uint16_t       len;
    bool           rec_overflow;
    char          *buf;
    uint32_t       u[6];       /* engine scratch (addresses, endpoint cursor, ...) */
} nh_job_t;

typedef struct {
    nh_job_t jobs[NH_JOB_MAX];
    uint32_t next_id;
    uint32_t boot;
    void *(*alloc)(size_t);
    void (*release)(void *);
} nh_jobs_t;

void nh_jobs_init(nh_jobs_t *t, uint32_t boot, void *(*alloc)(size_t), void (*release)(void *));
/* Creates a RUNNING job. Evicts the oldest finished job if the table is full.
 * Returns NULL (and *why) if every slot is running or memory is exhausted. */
nh_job_t *nh_jobs_create(nh_jobs_t *t, const char *op, const char *args, nh_owner_t owner, uint32_t now,
                         uint32_t timeout_ms, nh_code_t *why);
nh_job_t *nh_jobs_find(nh_jobs_t *t, uint32_t id);
nh_job_t *nh_jobs_running(nh_jobs_t *t);
/* Appends one JSON record line (no newline). Returns false if full. */
bool nh_jobs_record(nh_job_t *j, const char *line);
void nh_jobs_finish(nh_job_t *j, nh_job_state_t st, nh_code_t code, const char *detail, uint32_t now);
/* Times out overdue running jobs (returns the id of a job it timed out, or 0)
 * and frees finished jobs older than NH_JOB_EXPIRE_MS. */
uint32_t nh_jobs_tick(nh_jobs_t *t, uint32_t now);
const char *nh_job_state_name(nh_job_state_t s);
uint16_t nh_job_pages(const nh_job_t *j);
/* Returns the first record index of page (1-based) and count, honoring both
 * NH_JOB_PAGE_RECS and NH_JOB_PAGE_BYTES. Returns false for an invalid page. */
bool nh_job_page_range(const nh_job_t *j, uint16_t page, uint16_t *first, uint16_t *count);
const char *nh_job_rec(const nh_job_t *j, uint16_t i);

/* Job token "<boot hex8>-<id decimal>". */
void nh_job_token(uint32_t boot, uint32_t id, char out[24]);
/* Returns 1 for a token of this boot, 0 for a stale boot, -1 if malformed. */
int nh_job_token_parse(const char *tok, uint32_t boot, uint32_t *id);

#ifdef __cplusplus
}
#endif
