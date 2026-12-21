#include "nh_jobs.h"

#include <stdio.h>
#include <string.h>

#include "nh_proto.h"

const char *nh_code_name(nh_code_t c)
{
    switch (c) {
    case NH_CODE_OK: return "OK";
    case NH_CODE_BUSY: return "BUSY";
    case NH_CODE_UNSUPPORTED: return "UNSUPPORTED";
    case NH_CODE_TIMEOUT: return "TIMEOUT";
    case NH_CODE_INVALID: return "INVALID";
    case NH_CODE_DENIED: return "DENIED";
    case NH_CODE_RADIO_FAULT: return "RADIO_FAULT";
    case NH_CODE_PARTIAL: return "PARTIAL";
    case NH_CODE_ERROR: return "ERROR";
    }
    return "ERROR";
}

/* ---- governor ------------------------------------------------------------ */

static void gov_set(nh_gov_t *g, nh_gov_state_t s, uint32_t now)
{
    g->state = s;
    g->since = now;
}

void nh_gov_init(nh_gov_t *g, uint8_t allowed, uint32_t now)
{
    memset(g, 0, sizeof *g);
    g->allowed = allowed;
    gov_set(g, NH_GOV_BOOT, now);
}

void nh_gov_ready(nh_gov_t *g, uint32_t now)
{
    if (g->state == NH_GOV_BOOT || g->state == NH_GOV_RECOVERY) {
        g->owner = NH_OWNER_NONE;
        g->job = 0;
        g->fault[0] = 0;
        gov_set(g, NH_GOV_READY, now);
    }
}

nh_code_t nh_gov_admit(nh_gov_t *g, nh_owner_t owner, uint32_t job, uint32_t now)
{
    if (owner == NH_OWNER_NONE || !(g->allowed & NH_OWNER_BIT(owner))) {
        ++g->denials;
        return NH_CODE_UNSUPPORTED;
    }
    if (g->state == NH_GOV_FAULT || g->state == NH_GOV_RECOVERY) {
        ++g->denials;
        return NH_CODE_RADIO_FAULT;
    }
    if (g->state != NH_GOV_READY) {
        ++g->denials;
        return NH_CODE_BUSY;
    }
    g->owner = owner;
    g->job = job;
    ++g->admits;
    gov_set(g, NH_GOV_RUNNING, now);
    return NH_CODE_OK;
}

void nh_gov_stopping(nh_gov_t *g, uint32_t job, uint32_t now)
{
    if (g->state == NH_GOV_RUNNING && g->job == job) gov_set(g, NH_GOV_STOPPING, now);
}

void nh_gov_release(nh_gov_t *g, uint32_t job, uint32_t now)
{
    if ((g->state == NH_GOV_RUNNING || g->state == NH_GOV_STOPPING) && g->job == job) {
        g->owner = NH_OWNER_NONE;
        g->job = 0;
        gov_set(g, NH_GOV_READY, now);
    }
}

void nh_gov_job_finished(nh_gov_t *g, uint32_t job, bool sdk_pending, uint32_t now)
{
    if (sdk_pending) nh_gov_stopping(g, job, now);
    else nh_gov_release(g, job, now);
}

void nh_gov_fault(nh_gov_t *g, const char *why, uint32_t now)
{
    snprintf(g->fault, sizeof g->fault, "%s", why ? why : "fault");
    g->owner = NH_OWNER_NONE;
    g->job = 0;
    gov_set(g, NH_GOV_FAULT, now);
}

void nh_gov_recover(nh_gov_t *g, uint32_t now)
{
    if (g->state == NH_GOV_FAULT) gov_set(g, NH_GOV_RECOVERY, now);
}

const char *nh_gov_state_name(nh_gov_state_t s)
{
    switch (s) {
    case NH_GOV_BOOT: return "BOOT";
    case NH_GOV_READY: return "READY";
    case NH_GOV_RUNNING: return "RUNNING";
    case NH_GOV_STOPPING: return "STOPPING";
    case NH_GOV_FAULT: return "FAULT";
    case NH_GOV_RECOVERY: return "RECOVERY";
    }
    return "FAULT";
}

const char *nh_owner_name(nh_owner_t o)
{
    switch (o) {
    case NH_OWNER_NONE: return "NONE";
    case NH_OWNER_WIFI_DIAG: return "WIFI_DIAG";
    case NH_OWNER_ZIGBEE: return "ZIGBEE";
    case NH_OWNER_THREAD: return "THREAD";
    }
    return "NONE";
}

/* ---- jobs ---------------------------------------------------------------- */

void nh_jobs_init(nh_jobs_t *t, uint32_t boot, void *(*alloc)(size_t), void (*release)(void *))
{
    memset(t, 0, sizeof *t);
    t->boot = boot;
    t->next_id = 1;
    t->alloc = alloc;
    t->release = release;
}

static void job_free(nh_jobs_t *t, nh_job_t *j)
{
    if (j->buf && t->release) t->release(j->buf);
    memset(j, 0, sizeof *j);
}

nh_job_t *nh_jobs_create(nh_jobs_t *t, const char *op, const char *args, nh_owner_t owner, uint32_t now,
                         uint32_t timeout_ms, nh_code_t *why)
{
    nh_job_t *slot = NULL, *oldest = NULL;
    for (int i = 0; i < NH_JOB_MAX; ++i) {
        nh_job_t *j = &t->jobs[i];
        if (j->state == NH_JOB_FREE) {
            slot = j;
            break;
        }
        if (j->state != NH_JOB_RUNNING && (!oldest || (int32_t)(j->finished - oldest->finished) < 0)) oldest = j;
    }
    if (!slot && oldest) {
        job_free(t, oldest);
        slot = oldest;
    }
    if (!slot) {
        if (why) *why = NH_CODE_BUSY;
        return NULL;
    }
    char *buf = t->alloc ? (char *)t->alloc(NH_JOB_BUF) : NULL;
    if (!buf) {
        if (why) *why = NH_CODE_ERROR;
        return NULL;
    }
    memset(slot, 0, sizeof *slot);
    slot->buf = buf;
    slot->buf[0] = 0;
    slot->id = t->next_id++;
    if (t->next_id == 0) t->next_id = 1;
    snprintf(slot->op, sizeof slot->op, "%s", op ? op : "");
    snprintf(slot->args, sizeof slot->args, "%s", args ? args : "");
    slot->state = NH_JOB_RUNNING;
    slot->code = NH_CODE_OK;
    slot->owner = owner;
    slot->created = now;
    slot->deadline = now + timeout_ms;
    if (why) *why = NH_CODE_OK;
    return slot;
}

nh_job_t *nh_jobs_find(nh_jobs_t *t, uint32_t id)
{
    if (!id) return NULL;
    for (int i = 0; i < NH_JOB_MAX; ++i) {
        if (t->jobs[i].state != NH_JOB_FREE && t->jobs[i].id == id) return &t->jobs[i];
    }
    return NULL;
}

nh_job_t *nh_jobs_running(nh_jobs_t *t)
{
    for (int i = 0; i < NH_JOB_MAX; ++i) {
        if (t->jobs[i].state == NH_JOB_RUNNING) return &t->jobs[i];
    }
    return NULL;
}

bool nh_jobs_record(nh_job_t *j, const char *line)
{
    if (!j || !j->buf || j->state != NH_JOB_RUNNING) return false;
    size_t n = strlen(line);
    if (n == 0 || n >= NH_LINE_LIMIT || j->nrec >= NH_JOB_REC_MAX || (size_t)j->len + n + 1 > NH_JOB_BUF) {
        j->rec_overflow = true;
        return false;
    }
    j->off[j->nrec++] = j->len;
    memcpy(j->buf + j->len, line, n + 1);
    j->len = (uint16_t)(j->len + n + 1);
    return true;
}

void nh_jobs_finish(nh_job_t *j, nh_job_state_t st, nh_code_t code, const char *detail, uint32_t now)
{
    if (!j || j->state != NH_JOB_RUNNING) return;
    j->state = st;
    j->code = (code == NH_CODE_OK && j->rec_overflow) ? NH_CODE_PARTIAL : code;
    j->finished = now;
    if (detail) snprintf(j->detail, sizeof j->detail, "%s", detail);
    if (j->rec_overflow && j->detail[0] == 0) snprintf(j->detail, sizeof j->detail, "record table full");
}

uint32_t nh_jobs_tick(nh_jobs_t *t, uint32_t now)
{
    uint32_t timed_out = 0;
    for (int i = 0; i < NH_JOB_MAX; ++i) {
        nh_job_t *j = &t->jobs[i];
        if (j->state == NH_JOB_RUNNING && (int32_t)(now - j->deadline) >= 0) {
            timed_out = j->id;
            nh_jobs_finish(j, NH_JOB_FAILED, j->nrec ? NH_CODE_PARTIAL : NH_CODE_TIMEOUT,
                           j->nrec ? "deadline reached; partial results" : "deadline reached; no result", now);
        } else if (j->state != NH_JOB_FREE && j->state != NH_JOB_RUNNING &&
                   (uint32_t)(now - j->finished) >= NH_JOB_EXPIRE_MS) {
            job_free(t, j);
        }
    }
    return timed_out;
}

const char *nh_job_state_name(nh_job_state_t s)
{
    switch (s) {
    case NH_JOB_FREE: return "expired";
    case NH_JOB_RUNNING: return "running";
    case NH_JOB_DONE: return "done";
    case NH_JOB_FAILED: return "failed";
    case NH_JOB_CANCELLED: return "cancelled";
    }
    return "expired";
}

const char *nh_job_rec(const nh_job_t *j, uint16_t i)
{
    if (!j || !j->buf || i >= j->nrec) return NULL;
    return j->buf + j->off[i];
}

/* Pages are computed greedily from the first record so the result is stable
 * once records stop arriving. */
static uint16_t walk(const nh_job_t *j, uint16_t want_page, uint16_t *first, uint16_t *count)
{
    uint16_t page = 1, start = 0;
    while (start < j->nrec) {
        uint16_t n = 0;
        size_t bytes = 0;
        while (start + n < j->nrec && n < NH_JOB_PAGE_RECS) {
            size_t l = strlen(nh_job_rec(j, (uint16_t)(start + n))) + 1;
            if (n && bytes + l > NH_JOB_PAGE_BYTES) break;
            bytes += l;
            ++n;
        }
        if (page == want_page) {
            *first = start;
            *count = n;
            return page;
        }
        start = (uint16_t)(start + n);
        if (start < j->nrec) ++page;
    }
    return j->nrec ? page : 0;
}

uint16_t nh_job_pages(const nh_job_t *j)
{
    uint16_t f, c;
    if (!j || !j->nrec) return 0;
    return walk(j, 0xffff, &f, &c);
}

bool nh_job_page_range(const nh_job_t *j, uint16_t page, uint16_t *first, uint16_t *count)
{
    if (!j || page == 0) return false;
    *first = 0;
    *count = 0;
    if (!j->nrec) return page == 1;
    uint16_t f = 0, c = 0;
    if (walk(j, page, &f, &c) != page || c == 0) return false;
    *first = f;
    *count = c;
    return true;
}

void nh_job_token(uint32_t boot, uint32_t id, char out[24])
{
    snprintf(out, 24, "%08lx-%lu", (unsigned long)boot, (unsigned long)id);
}

int nh_job_token_parse(const char *tok, uint32_t boot, uint32_t *id)
{
    if (!tok || strlen(tok) < 10 || tok[8] != '-' || !nh_is_hex(tok, 8)) return -1;
    char b[9];
    memcpy(b, tok, 8);
    b[8] = 0;
    unsigned long v = 0;
    for (int i = 0; i < 8; ++i) {
        char c = b[i];
        v = (v << 4) | (unsigned long)(c <= '9' ? c - '0' : (c | 0x20) - 'a' + 10);
    }
    uint32_t n = 0;
    if (!nh_parse_u32(tok + 9, &n, 1, 0xffffffffu)) return -1;
    *id = n;
    return (uint32_t)v == boot ? 1 : 0;
}
