/*
 * Night Heron SENTINEL mesh firmware - Zigbee engine.
 *
 * ESP Zigbee SDK v2 (pinned in sdk.lock) on the ESP32-C5's native 802.15.4
 * radio, coordinator role, centralized security. Every record this engine
 * produces is built from a real SDK callback: scan beacons, ZDO responses,
 * ZCL read/report/default responses and app signals. A request that gets no
 * answer ends as TIMEOUT (or PARTIAL) - values are never synthesized.
 *
 * Policy:
 *  - No network is formed or opened at boot. A network that already exists in
 *    the zbstore dataset is resumed (that is the stack's persistent state).
 *  - Permit-join is off by default and bounded to 180 s when opened.
 *  - Network keys stay in stack-managed storage; nothing here reads or prints
 *    them.
 *
 * Concurrency: stack calls from other tasks hold esp_zigbee_lock; stack
 * callbacks run on the Zigbee task. Engine state is guarded by the app lock,
 * which is never held while acquiring the stack lock.
 */
#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#include "esp_check.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_zigbee.h"
#include "ezbee/zha.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nh_app.h"
#include "nh_jobs_api.h"
#include "nh_json.h"
#include "nh_proto.h"
#include "nh_radio_pending.h"
#include "nh_settings.h"
#include "nh_zcl_fmt.h"

static const char *TAG = "nh_zb";

#define EP             CONFIG_NH_ZB_ENDPOINT
#define ALL_CHANNELS   0x07FFF800u /* 11..26 */
#define DEV_MAX        24
#define EP_MAX         8
#define CL_MAX         12
#define REPORT_MAX     24
#define READ_MAX       8
#define LOCK_TICKS     pdMS_TO_TICKS(1500)

typedef struct {
    uint8_t  ep;
    uint16_t prof, dev;
    uint8_t  ver;
    uint8_t  nin, nout;
    uint16_t in[CL_MAX], out[CL_MAX];
} zb_ep_t;

enum { DEV_FREE = 0, DEV_JOINED, DEV_LEFT, DEV_UNAVAILABLE };
enum { SRC_ANNCE = 1, SRC_NEIGHBOR, SRC_RESTORE, SRC_UPDATE };

typedef struct {
    uint64_t ieee;
    uint16_t nwk;
    uint8_t  cap;
    uint8_t  state;
    uint8_t  src;
    uint8_t  nep;
    bool     interviewed;
    uint32_t seen;
    zb_ep_t  eps[EP_MAX];
} zb_dev_t;

typedef struct {
    uint16_t nwk;
    uint8_t  ep;
    uint16_t cl, attr;
    uint8_t  type;
    int8_t   rssi;
    uint8_t  lqi;
    uint32_t at;
    char     val[28];
} zb_report_t;

/* engine state: guarded by the app lock */
static struct {
    bool     stack_started; /* esp_zigbee_start called */
    bool     ready;         /* BDB initialization finished */
    bool     fault;
    bool     formed;
    uint8_t  permit;
    uint32_t permit_at;
    uint8_t  ch;
    uint16_t pan, nwk;
    uint64_t xpan, ieee;
    char     note[64];
    /* in-flight operations */
    nh_radio_pending_t form_work;
    nh_radio_pending_t scan_work;
    uint32_t iv_job;
    uint16_t iv_nwk;
    uint8_t  iv_eps[EP_MAX], iv_n, iv_i;
    uint32_t read_job;
    uint16_t read_nwk, read_cl;
    uint8_t  read_ep, read_n, read_got;
    uint16_t read_attrs[READ_MAX];
    uint32_t ctl_job;
    uint16_t ctl_nwk;
    uint8_t  ctl_ep;
    uint32_t nbr_job;
    uint32_t rep_job;
    uint16_t rep_nwk, rep_cl, rep_attr, rep_min, rep_max;
    uint8_t  rep_ep, rep_type, rep_stage;
    uint32_t rm_job;
    uint16_t rm_nwk;
    /* inventory and observations */
    zb_dev_t   *dev;
    zb_report_t rep[REPORT_MAX];
    uint8_t     rep_head, rep_count;
    uint32_t    reports_total;
    bool        inv_dirty;
} z;
/* The SDK request stays valid for the lifetime of an accepted scan. */
static ezb_nwk_scan_req_t s_scan_request;

static esp_timer_handle_t s_persist_timer, s_retry_timer, s_followup_timer, s_leave_timer, s_interview_timer;
static uint16_t s_read_buf[READ_MAX]; /* attr ids handed to the stack */

/* ---- helpers --------------------------------------------------------------- */

static uint64_t eui(const ezb_extaddr_t *a)
{
    return a->u64;
}

static void eui_set(ezb_extaddr_t *a, uint64_t v)
{
    a->u64 = v;
}

static const char *dev_state_name(uint8_t s)
{
    return s == DEV_JOINED ? "joined" : s == DEV_LEFT ? "left" : s == DEV_UNAVAILABLE ? "unavailable" : "free";
}

static const char *src_name(uint8_t s)
{
    return s == SRC_ANNCE ? "annce" : s == SRC_NEIGHBOR ? "neighbor" : s == SRC_RESTORE ? "restore" : "update";
}

static const char *type_from_cap(uint8_t cap)
{
    /* MAC capability bit 1: full function device (router capable) */
    return (cap & 0x02) ? "zr" : "zed";
}

/* caller holds app lock */
static zb_dev_t *dev_find_nwk(uint16_t nwk)
{
    for (int i = 0; i < DEV_MAX; ++i) {
        if (z.dev[i].state != DEV_FREE && z.dev[i].nwk == nwk) return &z.dev[i];
    }
    return NULL;
}

static zb_dev_t *dev_find_ieee(uint64_t ieee)
{
    for (int i = 0; i < DEV_MAX; ++i) {
        if (z.dev[i].state != DEV_FREE && z.dev[i].ieee == ieee) return &z.dev[i];
    }
    return NULL;
}

/* caller holds app lock; IEEE is the identity, the short address may change */
static zb_dev_t *dev_upsert(uint64_t ieee, uint16_t nwk, uint8_t cap, uint8_t src)
{
    zb_dev_t *d = dev_find_ieee(ieee);
    if (!d) {
        for (int i = 0; i < DEV_MAX && !d; ++i) {
            if (z.dev[i].state == DEV_FREE) d = &z.dev[i];
        }
        if (!d) { /* reuse the oldest departed entry */
            for (int i = 0; i < DEV_MAX; ++i) {
                if (z.dev[i].state != DEV_JOINED && (!d || (int32_t)(z.dev[i].seen - d->seen) < 0)) d = &z.dev[i];
            }
        }
        if (!d) return NULL;
        memset(d, 0, sizeof *d);
        d->ieee = ieee;
    }
    /* a different device that used to own this short address has moved on */
    for (int i = 0; i < DEV_MAX; ++i) {
        zb_dev_t *o = &z.dev[i];
        if (o != d && o->state == DEV_JOINED && o->nwk == nwk) o->state = DEV_UNAVAILABLE;
    }
    d->nwk = nwk;
    if (cap) d->cap = cap;
    d->state = DEV_JOINED;
    d->src = src;
    d->seen = nh_now_ms();
    z.inv_dirty = true;
    return d;
}

static void dev_record(nh_out_t *o, const zb_dev_t *d)
{
    char b[NH_JSON_LINE_MAX], eps[40] = "";
    nh_json_t j;
    for (int i = 0; i < d->nep; ++i) {
        char t[8];
        snprintf(t, sizeof t, "%s%u", i ? "," : "", d->eps[i].ep);
        strncat(eps, t, sizeof eps - strlen(eps) - 1);
    }
    nh_json_begin(&j, b, sizeof b);
    nh_json_str(&j, "t", "zb.dev");
    nh_json_hex(&j, "ieee", d->ieee, 16);
    nh_json_hex(&j, "short", d->nwk, 4);
    nh_json_hex(&j, "cap", d->cap, 2);
    nh_json_str(&j, "type", d->cap ? type_from_cap(d->cap) : "?");
    nh_json_str(&j, "state", dev_state_name(d->state));
    nh_json_str(&j, "src", src_name(d->src));
    nh_json_uint(&j, "seen_age", nh_now_ms() - d->seen);
    nh_json_str(&j, "eps", eps);
    nh_json_bool(&j, "interviewed", d->interviewed);
    if (nh_json_end(&j)) nh_out_line(o, b);
}

static void list16(char *out, size_t cap, const uint16_t *v, int n)
{
    out[0] = 0;
    for (int i = 0; i < n; ++i) {
        char t[8];
        snprintf(t, sizeof t, "%s%04x", i ? "," : "", v[i]);
        if (strlen(out) + strlen(t) + 1 >= cap) break;
        strcat(out, t);
    }
}

static void ep_record_line(char *b, size_t cap, uint16_t nwk, const zb_ep_t *e)
{
    char in[CL_MAX * 5 + 2], out[CL_MAX * 5 + 2];
    nh_json_t j;
    list16(in, sizeof in, e->in, e->nin);
    list16(out, sizeof out, e->out, e->nout);
    nh_json_begin(&j, b, cap);
    nh_json_str(&j, "t", "zb.ep");
    nh_json_hex(&j, "short", nwk, 4);
    nh_json_uint(&j, "ep", e->ep);
    nh_json_hex(&j, "prof", e->prof, 4);
    nh_json_hex(&j, "dev", e->dev, 4);
    nh_json_uint(&j, "ver", e->ver);
    nh_json_str(&j, "in", in);
    nh_json_str(&j, "out", out);
    nh_json_end(&j);
}

/* ---- persistence of the inventory (identity + descriptors only) ---------- */

typedef struct {
    uint32_t magic;
    uint8_t  count;
    zb_dev_t dev[DEV_MAX];
} zb_inv_blob_t;

static void persist_cb(void *arg)
{
    (void)arg;
    zb_inv_blob_t *b = nh_job_alloc(sizeof *b);
    if (!b) return;
    memset(b, 0, sizeof *b);
    b->magic = 0x4e485a31; /* NHZ1 */
    nh_lock();
    for (int i = 0; i < DEV_MAX; ++i) {
        if (z.dev[i].state != DEV_FREE) b->dev[b->count++] = z.dev[i];
    }
    z.inv_dirty = false;
    nh_unlock();
    esp_err_t err = nh_settings_blob_set("nhzb", "inv", b, sizeof *b);
    if (err != ESP_OK) ESP_LOGW(TAG, "inventory save failed: %s", esp_err_to_name(err));
    nh_job_release(b);
}

static void persist_soon(void)
{
    esp_timer_stop(s_persist_timer);
    esp_timer_start_once(s_persist_timer, 5 * 1000 * 1000);
}

static void inventory_restore(void)
{
    zb_inv_blob_t *b = nh_job_alloc(sizeof *b);
    if (!b) return;
    size_t len = sizeof *b;
    if (nh_settings_blob_get("nhzb", "inv", b, &len) == ESP_OK && len == sizeof *b && b->magic == 0x4e485a31) {
        nh_lock();
        for (int i = 0; i < b->count && i < DEV_MAX; ++i) {
            z.dev[i] = b->dev[i];
            /* membership after a restart is confirmed only by fresh evidence */
            z.dev[i].src = SRC_RESTORE;
        }
        nh_unlock();
        ESP_LOGI(TAG, "restored %u inventory entries", b->count);
    }
    nh_job_release(b);
}

/* Refreshes inventory from the coordinator's own neighbor table (children
 * and routers that are actually linked). Caller holds the stack lock. */
static void refresh_from_neighbors_locked(void)
{
    ezb_nwk_info_iterator_t it = EZB_NWK_INFO_ITERATOR_INIT;
    ezb_nwk_neighbor_info_t nb;
    int guard = 0;
    while (guard++ < 64 && ezb_nwk_get_next_neighbor(&it, &nb) == EZB_ERR_NONE) {
        nh_lock();
        uint8_t cap = nb.device_type == EZB_NWK_DEVICE_TYPE_ROUTER ? 0x8e : 0x80;
        zb_dev_t *d = dev_find_ieee(eui(&nb.ieee_addr));
        if (d) {
            d->nwk = nb.short_addr;
            d->state = DEV_JOINED;
            d->src = SRC_NEIGHBOR;
            d->seen = nh_now_ms();
        } else {
            dev_upsert(eui(&nb.ieee_addr), nb.short_addr, cap, SRC_NEIGHBOR);
        }
        nh_unlock();
    }
}

/* ---- network state cache (refreshed on the Zigbee task) ------------------- */

static void cache_network_locked(void)
{
    ezb_extpanid_t xp;
    ezb_extaddr_t me;
    ezb_nwk_get_extended_panid(&xp);
    ezb_nwk_get_extended_address(&me);
    uint8_t ch = ezb_nwk_get_current_channel();
    uint16_t pan = ezb_nwk_get_panid(), nwk = ezb_nwk_get_short_address();
    nh_lock();
    z.ch = ch;
    z.pan = pan;
    z.nwk = nwk;
    z.xpan = xp.u64;
    z.ieee = me.u64;
    nh_unlock();
}

/* ---- deferred work posted to the Zigbee task ------------------------------ */

static void bdb_init_cb(void *ctx)
{
    (void)ctx;
    ezb_bdb_start_top_level_commissioning(EZB_BDB_MODE_INITIALIZATION);
}

static void retry_timer_cb(void *arg)
{
    (void)arg;
    esp_zigbee_task_queue_post(bdb_init_cb, NULL);
}

static void issue_read_locked(uint32_t job, uint16_t nwk, uint8_t ep, uint16_t cl, const uint16_t *attrs, uint8_t n);
void nh_zb_report_bind(uint32_t job);

static void followup_read_cb(void *ctx)
{
    (void)ctx;
    nh_lock();
    uint32_t job = z.ctl_job;
    uint16_t nwk = z.ctl_nwk;
    uint8_t ep = z.ctl_ep;
    nh_unlock();
    if (!job || !nh_job_running(job)) return;
    static const uint16_t onoff = 0x0000;
    issue_read_locked(job, nwk, ep, 0x0006, &onoff, 1);
}

static void followup_timer_cb(void *arg)
{
    (void)arg;
    esp_zigbee_task_queue_post(followup_read_cb, NULL);
}

static void leave_timer_cb(void *arg)
{
    (void)arg;
    esp_zigbee_lock_acquire(portMAX_DELAY);
    esp_zigbee_factory_reset(); /* erases the zbstore dataset and reboots */
}

static nh_code_t start_interview(uint16_t nwk, uint32_t *job, char *detail, size_t dl, bool automatic);

static void interview_timer_cb(void *arg)
{
    (void)arg;
    /* interview the first announced device that has no descriptors yet */
    uint16_t target = 0xffff;
    nh_lock();
    for (int i = 0; i < DEV_MAX; ++i) {
        if (z.dev[i].state == DEV_JOINED && !z.dev[i].interviewed && z.dev[i].src == SRC_ANNCE) {
            target = z.dev[i].nwk;
            break;
        }
    }
    nh_unlock();
    if (target == 0xffff) return;
    uint32_t job = 0;
    char d[64];
    if (start_interview(target, &job, d, sizeof d, true) == NH_CODE_BUSY) {
        esp_timer_start_once(s_interview_timer, 5 * 1000 * 1000); /* governor busy: try again */
    }
}

/* ---- app signals ------------------------------------------------------------ */

static void formation_done(bool ok, uint8_t status)
{
    nh_lock();
    uint32_t job = z.form_work.job;
    uint32_t elapsed = job ? nh_now_ms() - z.form_work.started : 0;
    bool late = z.form_work.abandoned;
    if (job) nh_radio_pending_end(&z.form_work, job);
    z.formed = ok;
    if (ok) snprintf(z.note, sizeof z.note, late ? "network formed after job ended" : "network formed");
    else snprintf(z.note, sizeof z.note, late ? "late formation failure (bdb 0x%02x)" : "formation failed (bdb 0x%02x)", status);
    nh_unlock();
    ESP_LOGI(TAG, "formation callback job=%lu status=0x%02x elapsed=%lu ms%s",
             (unsigned long)job, status, (unsigned long)elapsed, late ? " (late)" : "");
    if (!job || !nh_job_running(job)) return;
    if (ok) {
        char b[NH_JSON_LINE_MAX];
        nh_json_t j;
        nh_lock();
        nh_json_begin(&j, b, sizeof b);
        nh_json_str(&j, "t", "zb.formed");
        nh_json_uint(&j, "ch", z.ch);
        nh_json_hex(&j, "pan", z.pan, 4);
        nh_json_hex(&j, "xpan", z.xpan, 16);
        nh_json_bool(&j, "permit", false);
        nh_json_end(&j);
        nh_unlock();
        nh_job_add(job, b);
        nh_job_end(job, NH_JOB_DONE, NH_CODE_OK, "network formed; joining closed");
    } else {
        char d[48];
        snprintf(d, sizeof d, "BDB formation status 0x%02x", status);
        nh_job_end(job, NH_JOB_FAILED, NH_CODE_ERROR, d);
    }
}

static bool signal_handler(const ezb_app_signal_t *sig)
{
    ezb_app_signal_type_t type = ezb_app_signal_get_type(sig);
    const void *params = ezb_app_signal_get_params(sig);
    switch (type) {
    case EZB_ZDO_SIGNAL_SKIP_STARTUP:
        ezb_bdb_start_top_level_commissioning(EZB_BDB_MODE_INITIALIZATION);
        break;
    case EZB_BDB_SIGNAL_DEVICE_FIRST_START:
    case EZB_BDB_SIGNAL_DEVICE_REBOOT: {
        ezb_bdb_comm_status_t st = params ? *(const ezb_bdb_comm_status_t *)params : 0xff;
        if (st == EZB_BDB_STATUS_SUCCESS) {
            bool resumed = !ezb_bdb_is_factory_new();
            cache_network_locked();
            if (resumed) refresh_from_neighbors_locked();
            nh_lock();
            z.ready = true;
            z.fault = false;
            z.formed = resumed;
            snprintf(z.note, sizeof z.note, resumed ? "existing network resumed (joining closed)"
                                                    : "stack ready; no network (FORM to create one)");
            nh_gov_ready(&g_nh.gov, nh_now_ms());
            nh_unlock();
            ESP_LOGI(TAG, "%s ch=%u pan=0x%04x", resumed ? "network resumed" : "factory new", z.ch, z.pan);
        } else {
            nh_lock();
            snprintf(z.note, sizeof z.note, "initialization failed (bdb 0x%02x); retrying", st);
            nh_unlock();
            esp_timer_start_once(s_retry_timer, 2 * 1000 * 1000);
        }
    } break;
    case EZB_BDB_SIGNAL_FORMATION: {
        ezb_bdb_comm_status_t st = params ? *(const ezb_bdb_comm_status_t *)params : 0xff;
        if (st == EZB_BDB_STATUS_SUCCESS) cache_network_locked();
        formation_done(st == EZB_BDB_STATUS_SUCCESS, st);
    } break;
    case EZB_NWK_SIGNAL_PERMIT_JOIN_STATUS: {
        uint8_t d = params ? *(const uint8_t *)params : 0;
        nh_lock();
        z.permit = d;
        z.permit_at = nh_now_ms();
        nh_unlock();
    } break;
    case EZB_ZDO_SIGNAL_DEVICE_ANNCE: {
        const ezb_zdo_signal_device_annce_params_t *p = params;
        if (!p) break;
        nh_lock();
        zb_dev_t *d = dev_upsert(eui(&p->device_addr), p->short_addr, p->capability, SRC_ANNCE);
        bool need = d && !d->interviewed;
        nh_unlock();
        persist_soon();
        ESP_LOGI(TAG, "device announce 0x%04x", p->short_addr);
        if (need) esp_timer_start_once(s_interview_timer, 1500 * 1000);
    } break;
    case EZB_ZDO_SIGNAL_DEVICE_UPDATE: {
        const ezb_zdo_signal_device_update_params_t *p = params;
        if (!p) break;
        nh_lock();
        dev_upsert(eui(&p->device_addr), p->short_addr, 0, SRC_UPDATE);
        nh_unlock();
        persist_soon();
    } break;
    case EZB_ZDO_SIGNAL_DEVICE_AUTHORIZED: {
        const ezb_zdo_signal_device_authorized_params_t *p = params;
        if (!p) break;
        nh_lock();
        dev_upsert(eui(&p->device_addr), p->short_addr, 0, SRC_UPDATE);
        nh_unlock();
    } break;
    case EZB_ZDO_SIGNAL_LEAVE_INDICATION: {
        const ezb_zdo_signal_leave_indication_params_t *p = params;
        if (!p) break;
        nh_lock();
        zb_dev_t *d = dev_find_ieee(eui(&p->device_addr));
        if (d) {
            d->state = DEV_LEFT;
            d->seen = nh_now_ms();
            z.inv_dirty = true;
        }
        nh_unlock();
        persist_soon();
    } break;
    case EZB_ZDO_SIGNAL_DEVICE_UNAVAILABLE: {
        const ezb_zdo_signal_device_unavailable_params_t *p = params;
        if (!p) break;
        nh_lock();
        zb_dev_t *d = dev_find_ieee(eui(&p->device_addr));
        if (d && d->state == DEV_JOINED) d->state = DEV_UNAVAILABLE;
        nh_unlock();
    } break;
    case EZB_ZDO_SIGNAL_LEAVE:
        nh_lock();
        z.formed = false;
        snprintf(z.note, sizeof z.note, "coordinator left the network");
        nh_unlock();
        break;
    default:
        ESP_LOGD(TAG, "signal %s", ezb_app_signal_to_string(type));
        break;
    }
    return true;
}

/* ---- ZCL responses ----------------------------------------------------------- */

static void attr_record(char *b, size_t cap, uint16_t nwk, uint8_t ep, uint16_t cl, uint16_t attr, uint8_t st,
                        uint8_t type, const void *value, const char *kind)
{
    char val[96] = "", raw[72] = "";
    nh_json_t j;
    if (st == 0x00 && value) {
        uint16_t size = ezb_zcl_get_attr_value_size(type, value);
        if (size != UINT16_MAX) nh_zcl_format(type, value, size, val, sizeof val, raw, sizeof raw);
    }
    nh_json_begin(&j, b, cap);
    nh_json_str(&j, "t", kind);
    nh_json_hex(&j, "short", nwk, 4);
    nh_json_uint(&j, "ep", ep);
    nh_json_hex(&j, "cl", cl, 4);
    nh_json_hex(&j, "attr", attr, 4);
    nh_json_hex(&j, "st", st, 2);
    if (st == 0x00) {
        nh_json_hex(&j, "type", type, 2);
        nh_json_str(&j, "kind", nh_zcl_type_name(type));
        nh_json_str(&j, "val", val);
        nh_json_str(&j, "raw", raw);
    }
    nh_json_end(&j);
}

static void on_read_rsp(const ezb_zcl_cmd_read_attr_rsp_message_t *m)
{
    const ezb_zcl_cmd_hdr_t *h = m->in.header;
    if (!h || h->src_addr.addr_mode != EZB_ADDR_MODE_SHORT) return;
    uint16_t nwk = h->src_addr.u.short_addr;
    nh_lock();
    uint32_t job = 0;
    bool report_stage = false, ctl = false;
    /* An explicit READ job owns matching responses; a mutation job (on/off
     * read-back, report setup) only receives responses nothing else claims. */
    if (z.read_job && z.read_nwk == nwk && z.read_cl == h->cluster_id) {
        job = z.read_job;
    } else if (z.ctl_job && z.ctl_nwk == nwk && h->cluster_id == 0x0006) {
        job = z.ctl_job;
        ctl = true;
    } else if (z.rep_job && z.rep_stage == 1 && z.rep_nwk == nwk && z.rep_cl == h->cluster_id) {
        job = z.rep_job;
        report_stage = true;
    }
    uint16_t rep_attr = z.rep_attr;
    zb_dev_t *d = dev_find_nwk(nwk);
    if (d) d->seen = nh_now_ms();
    nh_unlock();
    if (!job) return;
    if (!nh_job_running(job)) {
        /* Late reply to a job that already timed out or was cancelled: never
         * continue its remaining steps (e.g. a REPORT's bind). */
        nh_lock();
        if (z.read_job == job) z.read_job = 0;
        if (z.ctl_job == job) z.ctl_job = 0;
        if (z.rep_job == job) { z.rep_job = 0; z.rep_stage = 0; }
        nh_unlock();
        return;
    }
    char b[NH_JSON_LINE_MAX];
    uint8_t got = 0, rep_type = 0xff, rep_st = 0xff;
    for (ezb_zcl_read_attr_rsp_variable_t *v = m->in.variables; v; v = v->next) {
        attr_record(b, sizeof b, nwk, h->src_ep, h->cluster_id, v->attr_id, v->status, v->attr_type, v->attr_value,
                    "zb.attr");
        nh_job_add(job, b);
        ++got;
        if (report_stage && v->attr_id == rep_attr) {
            rep_st = v->status;
            rep_type = v->attr_type;
        }
    }
    if (report_stage) {
        if (rep_st != 0x00) {
            nh_lock();
            z.rep_job = 0;
            nh_unlock();
            nh_job_end(job, NH_JOB_FAILED, NH_CODE_ERROR, "attribute not readable; reporting not configured");
            return;
        }
        nh_lock();
        z.rep_type = rep_type;
        z.rep_stage = 2;
        nh_unlock();
        /* continue: bind the remote cluster to our endpoint (we are on the Zigbee task) */
        nh_zb_report_bind(job);
        return;
    }
    nh_lock();
    bool done;
    if (ctl) {
        z.ctl_job = 0;
        done = true;
    } else {
        z.read_got = (uint8_t)(z.read_got + got);
        done = z.read_got >= z.read_n;
        if (done) z.read_job = 0;
    }
    nh_unlock();
    if (done) nh_job_end(job, NH_JOB_DONE, NH_CODE_OK, ctl ? "command sent; state read back" : NULL);
}

static void report_ring_add(uint16_t nwk, uint8_t ep, uint16_t cl, const ezb_zcl_cmd_hdr_t *h,
                            const ezb_zcl_report_attr_variable_t *v)
{
    char val[28] = "", raw[8];
    uint16_t size = ezb_zcl_get_attr_value_size(v->attr_type, v->attr_value);
    if (size != UINT16_MAX) nh_zcl_format(v->attr_type, v->attr_value, size, val, sizeof val, raw, sizeof raw);
    nh_lock();
    zb_report_t *r = &z.rep[z.rep_head];
    z.rep_head = (uint8_t)((z.rep_head + 1) % REPORT_MAX);
    if (z.rep_count < REPORT_MAX) ++z.rep_count;
    ++z.reports_total;
    r->nwk = nwk;
    r->ep = ep;
    r->cl = cl;
    r->attr = v->attr_id;
    r->type = v->attr_type;
    r->rssi = h->rssi;
    r->lqi = h->lqi;
    r->at = nh_now_ms();
    snprintf(r->val, sizeof r->val, "%s", val);
    zb_dev_t *d = dev_find_nwk(nwk);
    if (d) d->seen = r->at;
    nh_unlock();
}

static void on_report(const ezb_zcl_cmd_report_attr_message_t *m)
{
    const ezb_zcl_cmd_hdr_t *h = m->in.header;
    if (!h || h->src_addr.addr_mode != EZB_ADDR_MODE_SHORT) return;
    for (ezb_zcl_report_attr_variable_t *v = m->in.variables; v; v = v->next) {
        report_ring_add(h->src_addr.u.short_addr, h->src_ep, h->cluster_id, h, v);
    }
}

static void on_default_rsp(const ezb_zcl_cmd_default_rsp_message_t *m)
{
    const ezb_zcl_cmd_hdr_t *h = m->in.header;
    if (!h || h->src_addr.addr_mode != EZB_ADDR_MODE_SHORT) return;
    nh_lock();
    uint32_t job = (z.ctl_job && z.ctl_nwk == h->src_addr.u.short_addr && h->cluster_id == 0x0006) ? z.ctl_job : 0;
    nh_unlock();
    if (!job) return;
    char b[NH_JSON_LINE_MAX];
    nh_json_t j;
    nh_json_begin(&j, b, sizeof b);
    nh_json_str(&j, "t", "zb.cmd");
    nh_json_hex(&j, "short", h->src_addr.u.short_addr, 4);
    nh_json_uint(&j, "ep", h->src_ep);
    nh_json_hex(&j, "cl", h->cluster_id, 4);
    nh_json_hex(&j, "cmd", m->in.rsp_to_cmd, 2);
    nh_json_hex(&j, "st", m->in.status_code, 2);
    nh_json_int(&j, "rssi", h->rssi);
    nh_json_uint(&j, "lqi", h->lqi);
    nh_json_end(&j);
    nh_job_add(job, b);
}

static void on_config_report_rsp(const ezb_zcl_cmd_config_report_rsp_message_t *m)
{
    const ezb_zcl_cmd_hdr_t *h = m->in.header;
    if (!h || h->src_addr.addr_mode != EZB_ADDR_MODE_SHORT) return;
    nh_lock();
    uint32_t job = (z.rep_job && z.rep_stage == 3 && z.rep_nwk == h->src_addr.u.short_addr) ? z.rep_job : 0;
    if (job) z.rep_job = 0;
    nh_unlock();
    if (!job) return;
    bool ok = true;
    char b[NH_JSON_LINE_MAX];
    for (ezb_zcl_config_report_rsp_variable_t *v = m->in.variables; v; v = v->next) {
        nh_json_t j;
        nh_json_begin(&j, b, sizeof b);
        nh_json_str(&j, "t", "zb.repcfg");
        nh_json_hex(&j, "short", h->src_addr.u.short_addr, 4);
        nh_json_hex(&j, "cl", h->cluster_id, 4);
        nh_json_hex(&j, "attr", v->attr_id, 4);
        nh_json_hex(&j, "st", v->status, 2);
        nh_json_end(&j);
        nh_job_add(job, b);
        if (v->status != 0x00) ok = false;
    }
    nh_job_end(job, ok ? NH_JOB_DONE : NH_JOB_FAILED, ok ? NH_CODE_OK : NH_CODE_ERROR,
               ok ? "reporting configured; reports appear in MESH ZB REPORTS" : "device rejected configuration");
}

static void zcl_action(ezb_zcl_core_action_callback_id_t id, void *message)
{
    switch (id) {
    case EZB_ZCL_CORE_READ_ATTR_RSP_CB_ID: on_read_rsp(message); break;
    case EZB_ZCL_CORE_REPORT_ATTR_CB_ID: on_report(message); break;
    case EZB_ZCL_CORE_DEFAULT_RSP_CB_ID: on_default_rsp(message); break;
    case EZB_ZCL_CORE_CONFIG_REPORT_RSP_CB_ID: on_config_report_rsp(message); break;
    default: break;
    }
}

/* ---- requests (Zigbee task or stack lock held) ---------------------------- */

/* Must run with the stack lock held (or on the Zigbee task). */
static void issue_read_locked(uint32_t job, uint16_t nwk, uint8_t ep, uint16_t cl, const uint16_t *attrs, uint8_t n)
{
    memcpy(s_read_buf, attrs, n * sizeof(uint16_t));
    ezb_zcl_read_attr_cmd_t req = {
        .cmd_ctrl =
            {
                .dst_addr = EZB_ADDRESS_SHORT(nwk),
                .dst_ep = ep,
                .src_ep = EP,
                .cluster_id = cl,
                .fc = {.direction = EZB_ZCL_CMD_DIRECTION_TO_SRV},
            },
        .payload = {.attr_number = n, .attr_field = s_read_buf},
    };
    ezb_err_t e = ezb_zcl_read_attr_cmd_req(&req);
    if (e != EZB_ERR_NONE) {
        char d[48];
        snprintf(d, sizeof d, "read request failed (0x%04x)", (unsigned)e);
        nh_lock();
        if (z.read_job == job) z.read_job = 0;
        if (z.ctl_job == job) z.ctl_job = 0;
        if (z.rep_job == job) z.rep_job = 0;
        nh_unlock();
        nh_job_end(job, NH_JOB_FAILED, NH_CODE_RADIO_FAULT, d);
    }
}

/* A NULL callback is the documented SDK completion indication. Never let a
 * stale callback clear a newer token, or turn an expired job into success. */
static void scan_finished(uint32_t job, bool ed)
{
    uint16_t n = nh_job_records(job);
    nh_lock();
    if (!nh_radio_pending_matches(&z.scan_work, job)) {
        nh_unlock();
        ESP_LOGW(TAG, "stale scan completion job=%lu", (unsigned long)job);
        return;
    }
    bool late = z.scan_work.abandoned;
    uint32_t elapsed = nh_now_ms() - z.scan_work.started;
    nh_radio_pending_end(&z.scan_work, job);
    if (late) snprintf(z.note, sizeof z.note, "%s SDK completed after job ended", ed ? "energy" : "scan");
    else snprintf(z.note, sizeof z.note, ed ? "energy: %u/16 channels recorded" : "scan: %u beacons recorded", n);
    nh_unlock();
    ESP_LOGI(TAG, "%s completion job=%lu records=%u elapsed=%lu ms%s", ed ? "energy" : "scan",
             (unsigned long)job, n, (unsigned long)elapsed, late ? " (late)" : "");
    if (late || !nh_job_running(job)) return;
    char d[64];
    if (ed) {
        snprintf(d, sizeof d, "energy detect: %u/16 channels measured", n);
        nh_job_end(job, n ? NH_JOB_DONE : NH_JOB_FAILED,
                   n == 16 ? NH_CODE_OK : n ? NH_CODE_PARTIAL : NH_CODE_RADIO_FAULT, d);
    } else {
        snprintf(d, sizeof d, "%u beacon(s) from 16 channels", n);
        nh_job_end(job, NH_JOB_DONE, NH_CODE_OK, d);
    }
}

static void scan_cb(ezb_nwk_active_scan_result_t *r, void *ctx)
{
    uint32_t job = (uint32_t)(uintptr_t)ctx;
    if (!r) {
        scan_finished(job, false);
        return;
    }
    nh_lock();
    bool live = nh_radio_pending_matches(&z.scan_work, job) && !z.scan_work.abandoned;
    nh_unlock();
    if (!live || nh_job_cancelled(job)) return;
    if (!nh_job_records(job)) ESP_LOGI(TAG, "first active scan result job=%lu ch=%u", (unsigned long)job, r->channel_number);
    char b[NH_JSON_LINE_MAX];
    nh_json_t j;
    nh_json_begin(&j, b, sizeof b);
    nh_json_str(&j, "t", "zb.net");
    nh_json_str(&j, "src", "active");
    nh_json_bool(&j, "beacon_req", true);
    nh_json_uint(&j, "ch", r->channel_number);
    nh_json_hex(&j, "pan", r->panid, 4);
    nh_json_hex(&j, "xpan", r->extpanid.u64, 16);
    nh_json_hex(&j, "router", r->shortaddr, 4);
    nh_json_uint(&j, "lqi", r->lqa);
    nh_json_int(&j, "rssi", r->rssi);
    nh_json_bool(&j, "permit", r->permit_join);
    nh_json_bool(&j, "rcap", r->router_capacity);
    nh_json_bool(&j, "ecap", r->enddev_capacity);
    nh_json_uint(&j, "stack", r->stack_profile);
    nh_json_uint(&j, "upd", r->nwk_update_id);
    if (nh_json_end(&j)) nh_job_add(job, b);
}

static void ed_cb(ezb_nwk_ed_scan_result_t *r, void *ctx)
{
    uint32_t job = (uint32_t)(uintptr_t)ctx;
    if (!r) {
        scan_finished(job, true);
        return;
    }
    if (nh_job_cancelled(job)) return;
    nh_lock();
    bool unique = nh_radio_pending_channel(&z.scan_work, job, r->channel_number);
    nh_unlock();
    if (!unique) return;
    if (!nh_job_records(job)) ESP_LOGI(TAG, "first energy result job=%lu ch=%u", (unsigned long)job, r->channel_number);
    char b[96];
    nh_json_t j;
    nh_json_begin(&j, b, sizeof b);
    nh_json_str(&j, "t", "zb.ed");
    nh_json_uint(&j, "ch", r->channel_number);
    nh_json_int(&j, "max_rssi", r->max_rssi);
    if (nh_json_end(&j)) nh_job_add(job, b);
}

static void simple_desc_next(uint32_t job);

static void simple_desc_cb(const ezb_zdo_simple_desc_req_result_t *res, void *ctx)
{
    uint32_t job = (uint32_t)(uintptr_t)ctx;
    if (!nh_job_running(job)) return;
    if (res->error == EZB_ERR_NONE && res->rsp && res->rsp->status == EZB_ZDP_STATUS_SUCCESS) {
        const ezb_af_simple_desc_t *s = &res->rsp->desc;
        zb_ep_t e = {.ep = s->ep_id, .prof = s->app_profile_id, .dev = s->app_device_id, .ver = s->app_device_version};
        e.nin = s->app_input_cluster_count > CL_MAX ? CL_MAX : s->app_input_cluster_count;
        e.nout = s->app_output_cluster_count > CL_MAX ? CL_MAX : s->app_output_cluster_count;
        for (int i = 0; i < e.nin; ++i) e.in[i] = s->app_cluster_list[i];
        for (int i = 0; i < e.nout; ++i) e.out[i] = s->app_cluster_list[s->app_input_cluster_count + i];
        nh_lock();
        uint16_t nwk = z.iv_nwk;
        zb_dev_t *d = dev_find_nwk(nwk);
        if (d) {
            int slot = -1;
            for (int i = 0; i < d->nep; ++i) {
                if (d->eps[i].ep == e.ep) slot = i;
            }
            if (slot < 0 && d->nep < EP_MAX) slot = d->nep++;
            if (slot >= 0) d->eps[slot] = e;
            z.inv_dirty = true;
        }
        nh_unlock();
        char b[NH_JSON_LINE_MAX];
        ep_record_line(b, sizeof b, nwk, &e);
        nh_job_add(job, b);
    } else {
        char b[128];
        nh_json_t j;
        nh_json_begin(&j, b, sizeof b);
        nh_json_str(&j, "t", "err");
        nh_json_str(&j, "code", res->error == EZB_ERR_TIMEOUT ? "TIMEOUT" : "ERROR");
        nh_json_str(&j, "detail", "simple descriptor not returned");
        nh_json_end(&j);
        nh_job_add(job, b);
    }
    simple_desc_next(job);
}

static void simple_desc_next(uint32_t job)
{
    nh_lock();
    if (z.iv_job != job) {
        nh_unlock();
        return;
    }
    if (z.iv_i >= z.iv_n) {
        zb_dev_t *d = dev_find_nwk(z.iv_nwk);
        if (d) d->interviewed = true;
        z.iv_job = 0;
        nh_unlock();
        persist_soon();
        nh_job_end(job, NH_JOB_DONE, NH_CODE_OK, "active endpoints and simple descriptors read");
        esp_timer_start_once(s_interview_timer, 2 * 1000 * 1000); /* next un-interviewed device, if any */
        return;
    }
    uint8_t ep = z.iv_eps[z.iv_i++];
    uint16_t nwk = z.iv_nwk;
    nh_unlock();
    ezb_zdo_simple_desc_req_t req = {
        .dst_nwk_addr = nwk,
        .field = {.nwk_addr_of_interest = nwk, .endpoint = ep},
        .cb = simple_desc_cb,
        .user_ctx = (void *)(uintptr_t)job,
    };
    if (ezb_zdo_simple_desc_req(&req) != EZB_ERR_NONE) {
        nh_lock();
        z.iv_job = 0;
        nh_unlock();
        nh_job_end(job, NH_JOB_FAILED, NH_CODE_RADIO_FAULT, "simple descriptor request not accepted");
    }
}

static void active_ep_cb(const ezb_zdo_active_ep_req_result_t *res, void *ctx)
{
    uint32_t job = (uint32_t)(uintptr_t)ctx;
    if (!nh_job_running(job)) return;
    if (res->error != EZB_ERR_NONE || !res->rsp || res->rsp->status != EZB_ZDP_STATUS_SUCCESS) {
        nh_lock();
        z.iv_job = 0;
        nh_unlock();
        nh_job_end(job, NH_JOB_FAILED, res->error == EZB_ERR_TIMEOUT ? NH_CODE_TIMEOUT : NH_CODE_ERROR,
                   res->error == EZB_ERR_TIMEOUT ? "no response (sleeping or absent device)" : "active endpoint request failed");
        return;
    }
    nh_lock();
    z.iv_n = res->rsp->active_ep_count > EP_MAX ? EP_MAX : res->rsp->active_ep_count;
    for (int i = 0; i < z.iv_n; ++i) z.iv_eps[i] = res->rsp->active_ep_list[i];
    z.iv_i = 0;
    zb_dev_t *d = dev_find_nwk(z.iv_nwk);
    if (d) d->nep = 0;
    nh_unlock();
    simple_desc_next(job);
}

static void lqi_cb(const ezb_zdo_nwk_mgmt_lqi_req_result_t *res, void *ctx)
{
    uint32_t job = (uint32_t)(uintptr_t)ctx;
    if (!nh_job_running(job)) return;
    static const char *types[] = {"zc", "zr", "zed", "?"};
    static const char *rels[] = {"parent", "child", "sibling", "none", "prev_child", "unauth_child", "?", "?"};
    if (res->error != EZB_ERR_NONE || !res->rsp || res->rsp->status != EZB_ZDP_STATUS_SUCCESS) {
        uint16_t got = nh_job_records(job);
        nh_lock();
        z.nbr_job = 0;
        nh_unlock();
        nh_job_end(job, got ? NH_JOB_DONE : NH_JOB_FAILED,
                   got ? NH_CODE_PARTIAL : (res->error == EZB_ERR_TIMEOUT ? NH_CODE_TIMEOUT : NH_CODE_UNSUPPORTED),
                   got ? "neighbor table partially returned" : "Mgmt_Lqi not answered or not supported");
        return;
    }
    const ezb_zdp_nwk_mgmt_lqi_rsp_field_t *r = res->rsp;
    char b[NH_JSON_LINE_MAX];
    for (int i = 0; i < r->neighbor_table_list_count; ++i) {
        const ezb_zdp_nwk_mgmt_lqi_neighbor_table_entry_t *e = &r->neighbor_table_list[i];
        nh_json_t j;
        nh_json_begin(&j, b, sizeof b);
        nh_json_str(&j, "t", "zb.nbr");
        nh_json_str(&j, "src", "mgmt_lqi");
        nh_json_hex(&j, "ieee", e->extended_addr.u64, 16);
        nh_json_hex(&j, "short", e->nwk_addr, 4);
        nh_json_str(&j, "type", types[e->device_type & 3]);
        nh_json_str(&j, "rel", rels[e->affinity & 7]);
        nh_json_uint(&j, "depth", e->device_depth);
        nh_json_uint(&j, "lqi", e->lqa);
        nh_json_bool(&j, "rxon", e->rx_on_when_idle == 1);
        nh_json_end(&j);
        nh_job_add(job, b);
    }
    uint8_t next = (uint8_t)(r->start_index + r->neighbor_table_list_count);
    if (r->neighbor_table_list_count && next < r->neighbor_table_entries && next < 64) {
        nh_lock();
        nh_job_t *jj = nh_jobs_find(&g_nh.jobs, job);
        uint16_t dst = jj ? (uint16_t)jj->u[0] : 0xffff;
        nh_unlock();
        if (dst == 0xffff) return;
        ezb_zdo_nwk_mgmt_lqi_req_t req = {.dst_nwk_addr = dst, .field = {.start_index = next}, .cb = lqi_cb,
                                          .user_ctx = (void *)(uintptr_t)job};
        if (ezb_zdo_nwk_mgmt_lqi_req(&req) == EZB_ERR_NONE) return;
    }
    nh_lock();
    z.nbr_job = 0;
    nh_unlock();
    char d[48];
    snprintf(d, sizeof d, "%u of %u table entries", next, r->neighbor_table_entries);
    nh_job_end(job, NH_JOB_DONE, next < r->neighbor_table_entries ? NH_CODE_PARTIAL : NH_CODE_OK, d);
}

static void bind_cb(const ezb_zdp_bind_req_result_t *res, void *ctx)
{
    uint32_t job = (uint32_t)(uintptr_t)ctx;
    if (!nh_job_running(job)) return;
    uint8_t st = res->rsp ? res->rsp->status : 0xff;
    char b[128];
    nh_json_t j;
    nh_json_begin(&j, b, sizeof b);
    nh_json_str(&j, "t", "zb.bind");
    nh_json_hex(&j, "st", st, 2);
    nh_json_bool(&j, "ok", res->error == EZB_ERR_NONE && st == EZB_ZDP_STATUS_SUCCESS);
    nh_json_end(&j);
    nh_job_add(job, b);
    if (res->error != EZB_ERR_NONE || st != EZB_ZDP_STATUS_SUCCESS) {
        nh_lock();
        z.rep_job = 0;
        nh_unlock();
        nh_job_end(job, NH_JOB_FAILED, res->error == EZB_ERR_TIMEOUT ? NH_CODE_TIMEOUT : NH_CODE_ERROR,
                   "bind to coordinator refused or unanswered");
        return;
    }
    nh_lock();
    z.rep_stage = 3;
    ezb_zcl_config_report_record_t rec = {.direction = EZB_ZCL_REPORTING_SEND, .attr_id = z.rep_attr};
    rec.client.attr_type = z.rep_type;
    rec.client.min_interval = z.rep_min;
    rec.client.max_interval = z.rep_max;
    rec.client.reportable_change.u64 = 0;
    uint16_t nwk = z.rep_nwk, cl = z.rep_cl;
    uint8_t ep = z.rep_ep;
    nh_unlock();
    ezb_zcl_config_report_cmd_t req = {
        .cmd_ctrl = {.dst_addr = EZB_ADDRESS_SHORT(nwk), .dst_ep = ep, .src_ep = EP, .cluster_id = cl,
                     .fc = {.direction = EZB_ZCL_CMD_DIRECTION_TO_SRV}},
        .payload = {.record_number = 1, .record_field = &rec},
    };
    if (ezb_zcl_config_report_cmd_req(&req) != EZB_ERR_NONE) {
        nh_lock();
        z.rep_job = 0;
        nh_unlock();
        nh_job_end(job, NH_JOB_FAILED, NH_CODE_RADIO_FAULT, "configure reporting not accepted by stack");
    }
}

/* Runs on the Zigbee task (from on_read_rsp). */
void nh_zb_report_bind(uint32_t job)
{
    nh_lock();
    uint16_t nwk = z.rep_nwk, cl = z.rep_cl;
    uint8_t ep = z.rep_ep;
    zb_dev_t *d = dev_find_nwk(nwk);
    uint64_t ieee = d ? d->ieee : 0;
    uint64_t me = z.ieee;
    nh_unlock();
    if (!ieee) {
        ezb_extaddr_t a;
        if (ezb_address_extended_by_short(nwk, &a) == EZB_ERR_NONE) ieee = a.u64;
    }
    if (!ieee) {
        nh_lock();
        z.rep_job = 0;
        nh_unlock();
        nh_job_end(job, NH_JOB_FAILED, NH_CODE_INVALID, "device IEEE address unknown");
        return;
    }
    ezb_zdo_bind_req_t req = {
        .dst_nwk_addr = nwk,
        .field = {.src_ep = ep, .cluster_id = cl, .dst_addr_mode = EZB_ADDR_MODE_EXT, .dst_ep = EP},
        .cb = bind_cb,
        .user_ctx = (void *)(uintptr_t)job,
    };
    eui_set(&req.field.src_addr, ieee);
    eui_set(&req.field.dst_addr.extended_addr, me);
    if (ezb_zdo_bind_req(&req) != EZB_ERR_NONE) {
        nh_lock();
        z.rep_job = 0;
        nh_unlock();
        nh_job_end(job, NH_JOB_FAILED, NH_CODE_RADIO_FAULT, "bind request not accepted by stack");
    }
}

static void leave_cb(const ezb_zdo_nwk_mgmt_leave_req_result_t *res, void *ctx)
{
    uint32_t job = (uint32_t)(uintptr_t)ctx;
    if (!nh_job_running(job)) return;
    uint8_t st = res->rsp ? res->rsp->status : 0xff;
    bool ok = res->error == EZB_ERR_NONE && st == EZB_ZDP_STATUS_SUCCESS;
    nh_lock();
    zb_dev_t *d = dev_find_nwk(z.rm_nwk);
    if (ok && d) {
        d->state = DEV_LEFT;
        z.inv_dirty = true;
    }
    z.rm_job = 0;
    nh_unlock();
    if (ok) persist_soon();
    nh_job_end(job, ok ? NH_JOB_DONE : NH_JOB_FAILED, ok ? NH_CODE_OK : (res->error == EZB_ERR_TIMEOUT ? NH_CODE_TIMEOUT : NH_CODE_ERROR),
               ok ? "device acknowledged leave" : "leave not acknowledged");
}

/* ---- engine operations (called from server/console tasks) ---------------- */

static nh_code_t need_ready(bool need_network, char *detail, size_t dl)
{
    nh_lock();
    bool ready = z.ready, formed = z.formed, fault = z.fault;
    bool scan_pending = z.scan_work.job != 0, form_pending = z.form_work.job != 0;
    bool ended = scan_pending ? z.scan_work.abandoned : z.form_work.abandoned;
    nh_unlock();
    if (fault) {
        snprintf(detail, dl, "zigbee stack fault");
        return NH_CODE_RADIO_FAULT;
    }
    if (!ready) {
        snprintf(detail, dl, "zigbee stack initializing");
        return NH_CODE_BUSY;
    }
    if (scan_pending || form_pending) {
        snprintf(detail, dl, "%s SDK completion pending%s", scan_pending ? "scan" : "formation",
                 ended ? " (job ended)" : "");
        return NH_CODE_BUSY;
    }
    if (need_network && !formed) {
        snprintf(detail, dl, "no network; ZB FORM first (authorized)");
        return NH_CODE_INVALID;
    }
    return NH_CODE_OK;
}

static bool stack_lock(char *detail, size_t dl)
{
    if (esp_zigbee_lock_acquire(LOCK_TICKS)) return true;
    snprintf(detail, dl, "zigbee stack busy");
    return false;
}

static nh_code_t start_scan(bool ed, uint32_t *job, char *detail, size_t dl)
{
    nh_code_t c = need_ready(false, detail, dl);
    if (c != NH_CODE_OK) return c;
    c = nh_job_begin(ed ? "zb.energy" : "zb.scan", "ch 11-26", NH_OWNER_ZIGBEE, 20000, false, job);
    if (c != NH_CODE_OK) {
        snprintf(detail, dl, "radio governor");
        return c;
    }
    if (!stack_lock(detail, dl)) {
        nh_job_end(*job, NH_JOB_FAILED, NH_CODE_BUSY, detail);
        return NH_CODE_BUSY;
    }
    nh_lock();
    bool reserved = !z.form_work.job && nh_radio_pending_begin(&z.scan_work, *job, nh_now_ms());
    if (reserved) snprintf(z.note, sizeof z.note, "%s submitted to SDK", ed ? "energy" : "scan");
    nh_unlock();
    if (!reserved) {
        esp_zigbee_lock_release();
        snprintf(detail, dl, "another SDK operation still completing");
        nh_job_end(*job, NH_JOB_FAILED, NH_CODE_BUSY, detail);
        return NH_CODE_BUSY;
    }
    s_scan_request = (ezb_nwk_scan_req_t){
        .scan_type = ed ? EZB_NWK_SCAN_TYPE_ED : EZB_NWK_SCAN_TYPE_ACTIVE,
        .scan_duration = 3,
        .scan_channels = ALL_CHANNELS,
        .user_ctx = (void *)(uintptr_t)*job,
    };
    if (ed) {
        s_scan_request.ed_scan_cb = ed_cb;
    } else {
        s_scan_request.active_scan_cb = scan_cb;
    }
    ESP_LOGI(TAG, "submit %s job=%lu mask=0x%08lx duration=3", ed ? "energy" : "scan",
             (unsigned long)*job, (unsigned long)ALL_CHANNELS);
    ezb_err_t e = ezb_nwk_scan(&s_scan_request);
    esp_zigbee_lock_release();
    ESP_LOGI(TAG, "%s submission job=%lu result=0x%04x", ed ? "energy" : "scan",
             (unsigned long)*job, (unsigned)e);
    if (e != EZB_ERR_NONE) {
        nh_lock();
        if (nh_radio_pending_end(&z.scan_work, *job))
            snprintf(z.note, sizeof z.note, "scan submission rejected (0x%04x)", (unsigned)e);
        nh_unlock();
        snprintf(detail, dl, "scan not accepted (0x%04x)%s", (unsigned)e,
                 e == EZB_ERR_INV_STATE ? " invalid stack state" : "");
        nh_code_t result = e == EZB_ERR_BUSY ? NH_CODE_BUSY : NH_CODE_RADIO_FAULT;
        nh_job_end(*job, NH_JOB_FAILED, result, detail);
        return result;
    }
    return NH_CODE_OK;
}

static nh_code_t start_interview(uint16_t nwk, uint32_t *job, char *detail, size_t dl, bool automatic)
{
    nh_code_t c = need_ready(true, detail, dl);
    if (c != NH_CODE_OK) return c;
    nh_lock();
    bool known = dev_find_nwk(nwk) != NULL;
    nh_unlock();
    if (!known) {
        snprintf(detail, dl, "unknown device 0x%04x (not in inventory)", nwk);
        return NH_CODE_INVALID;
    }
    char args[16];
    snprintf(args, sizeof args, "0x%04x%s", nwk, automatic ? " auto" : "");
    c = nh_job_begin("zb.interview", args, NH_OWNER_ZIGBEE, 30000, false, job);
    if (c != NH_CODE_OK) {
        snprintf(detail, dl, "radio governor");
        return c;
    }
    nh_lock();
    z.iv_job = *job;
    z.iv_nwk = nwk;
    z.iv_n = z.iv_i = 0;
    nh_unlock();
    if (!stack_lock(detail, dl)) {
        nh_job_end(*job, NH_JOB_FAILED, NH_CODE_BUSY, detail);
        return NH_CODE_BUSY;
    }
    ezb_zdo_active_ep_req_t req = {.dst_nwk_addr = nwk, .field = {.nwk_addr_of_interest = nwk}, .cb = active_ep_cb,
                                   .user_ctx = (void *)(uintptr_t)*job};
    ezb_err_t e = ezb_zdo_active_ep_req(&req);
    esp_zigbee_lock_release();
    if (e != EZB_ERR_NONE) {
        nh_lock();
        z.iv_job = 0;
        nh_unlock();
        snprintf(detail, dl, "active endpoint request not accepted (0x%04x)", (unsigned)e);
        nh_job_end(*job, NH_JOB_FAILED, NH_CODE_RADIO_FAULT, detail);
        return NH_CODE_RADIO_FAULT;
    }
    return NH_CODE_OK;
}

static nh_code_t start_read(uint16_t nwk, uint8_t ep, uint16_t cl, const uint16_t *attrs, uint8_t n, uint32_t *job,
                            char *detail, size_t dl)
{
    nh_code_t c = need_ready(true, detail, dl);
    if (c != NH_CODE_OK) return c;
    char args[40];
    snprintf(args, sizeof args, "0x%04x ep%u 0x%04x n=%u", nwk, ep, cl, n);
    c = nh_job_begin("zb.read", args, NH_OWNER_ZIGBEE, 12000, false, job);
    if (c != NH_CODE_OK) {
        snprintf(detail, dl, "radio governor");
        return c;
    }
    nh_lock();
    z.read_job = *job;
    z.read_nwk = nwk;
    z.read_ep = ep;
    z.read_cl = cl;
    z.read_n = n;
    z.read_got = 0;
    memcpy(z.read_attrs, attrs, n * sizeof(uint16_t));
    nh_unlock();
    if (!stack_lock(detail, dl)) {
        nh_job_end(*job, NH_JOB_FAILED, NH_CODE_BUSY, detail);
        return NH_CODE_BUSY;
    }
    issue_read_locked(*job, nwk, ep, cl, attrs, n);
    esp_zigbee_lock_release();
    return nh_job_running(*job) ? NH_CODE_OK : NH_CODE_RADIO_FAULT;
}

static nh_code_t start_nbr(uint16_t nwk, uint32_t *job, char *detail, size_t dl)
{
    nh_code_t c = need_ready(true, detail, dl);
    if (c != NH_CODE_OK) return c;
    char args[12];
    snprintf(args, sizeof args, "0x%04x", nwk);
    c = nh_job_begin("zb.nbr", args, NH_OWNER_ZIGBEE, 20000, false, job);
    if (c != NH_CODE_OK) {
        snprintf(detail, dl, "radio governor");
        return c;
    }
    nh_lock();
    z.nbr_job = *job;
    nh_job_t *j = nh_jobs_find(&g_nh.jobs, *job);
    if (j) j->u[0] = nwk;
    nh_unlock();
    if (!stack_lock(detail, dl)) {
        nh_job_end(*job, NH_JOB_FAILED, NH_CODE_BUSY, detail);
        return NH_CODE_BUSY;
    }
    ezb_zdo_nwk_mgmt_lqi_req_t req = {.dst_nwk_addr = nwk, .field = {.start_index = 0}, .cb = lqi_cb,
                                      .user_ctx = (void *)(uintptr_t)*job};
    ezb_err_t e = ezb_zdo_nwk_mgmt_lqi_req(&req);
    esp_zigbee_lock_release();
    if (e != EZB_ERR_NONE) {
        snprintf(detail, dl, "Mgmt_Lqi not accepted (0x%04x)", (unsigned)e);
        nh_job_end(*job, NH_JOB_FAILED, NH_CODE_RADIO_FAULT, detail);
        return NH_CODE_RADIO_FAULT;
    }
    return NH_CODE_OK;
}

static nh_code_t zb_start(int argc, char **argv, uint32_t *job, char *detail, size_t dl)
{
    if (!z.dev) {
        snprintf(detail, dl, "Zigbee inventory unavailable (no memory at boot)");
        return NH_CODE_RADIO_FAULT;
    }
    /* argv[0] == "ZB" */
    const char *op = argv[1];
    uint16_t nwk = 0, cl = 0;
    uint32_t ep = 0;
    if (!strcmp(op, "SCAN") && argc == 2) return start_scan(false, job, detail, dl);
    if (!strcmp(op, "ENERGY") && argc == 2) return start_scan(true, job, detail, dl);
    if (!strcmp(op, "INTERVIEW") && argc == 3) {
        if (!nh_parse_hex16(argv[2], &nwk)) goto bad;
        return start_interview(nwk, job, detail, dl, false);
    }
    if (!strcmp(op, "READ") && argc == 6) {
        uint16_t attrs[READ_MAX];
        int n = nh_parse_hex16_list(argv[5], attrs, READ_MAX);
        if (!nh_parse_hex16(argv[2], &nwk) || !nh_parse_u32(argv[3], &ep, 1, 240) || !nh_parse_hex16(argv[4], &cl) ||
            n < 1) {
            goto bad;
        }
        return start_read(nwk, (uint8_t)ep, cl, attrs, (uint8_t)n, job, detail, dl);
    }
    if (!strcmp(op, "NBR") && argc == 3) {
        if (!nh_parse_hex16(argv[2], &nwk)) goto bad;
        return start_nbr(nwk, job, detail, dl);
    }
bad:
    snprintf(detail, dl, "ZB SCAN|ENERGY|INTERVIEW <short>|READ <short> <ep> <cluster> <attr,..>|NBR <short>");
    return NH_CODE_INVALID;
}

static void state_record(nh_out_t *out);

static nh_code_t zb_mutate(int argc, char **argv, uint32_t *job, nh_out_t *out, char *detail, size_t dl)
{
    if (!z.dev) {
        snprintf(detail, dl, "Zigbee inventory unavailable (no memory at boot)");
        return NH_CODE_RADIO_FAULT;
    }
    /* Mutations must not overtake an abandoned scan or formation. */
    nh_code_t ready = need_ready(false, detail, dl);
    if (ready != NH_CODE_OK) return ready;
    const char *op = argv[1];
    uint32_t v = 0, ep = 0;
    uint16_t nwk = 0;
    char b[NH_JSON_LINE_MAX];
    nh_json_t j;
    if (!strcmp(op, "FORM") && argc == 3) {
        if (!nh_parse_u32(argv[2], &v, 11, 26)) {
            snprintf(detail, dl, "channel must be 11-26");
            return NH_CODE_INVALID;
        }
        nh_code_t c = need_ready(false, detail, dl);
        if (c != NH_CODE_OK) return c;
        nh_lock();
        bool formed = z.formed, forming = z.form_work.job != 0;
        nh_unlock();
        if (formed || forming) {
            snprintf(detail, dl, formed ? "a network already exists; ZB LEAVE first" : "formation in progress");
            return NH_CODE_INVALID;
        }
        char args[8];
        snprintf(args, sizeof args, "ch%lu", (unsigned long)v);
        c = nh_job_begin("zb.form", args, NH_OWNER_ZIGBEE, 30000, true, job);
        if (c != NH_CODE_OK) {
            snprintf(detail, dl, "radio governor");
            return c;
        }
        nh_lock();
        bool reserved = !z.scan_work.job && !z.formed && nh_radio_pending_begin(&z.form_work, *job, nh_now_ms());
        if (reserved) snprintf(z.note, sizeof z.note, "forming on channel %lu", (unsigned long)v);
        nh_unlock();
        if (!reserved) {
            snprintf(detail, dl, "another SDK operation still completing or network exists");
            nh_job_end(*job, NH_JOB_FAILED, NH_CODE_BUSY, detail);
            return NH_CODE_BUSY;
        }
        if (!stack_lock(detail, dl)) {
            nh_lock();
            nh_radio_pending_end(&z.form_work, *job);
            snprintf(z.note, sizeof z.note, "formation stack lock unavailable");
            nh_unlock();
            nh_job_end(*job, NH_JOB_FAILED, NH_CODE_BUSY, detail);
            return NH_CODE_BUSY;
        }
        /* SDK 2.1.1 documents nonzero masks. Restrict both scans to the user-
         * selected channel and check each setter before initiating BDB. */
        uint32_t mask = 1u << v;
        const char *step = "primary mask";
        ezb_err_t e = ezb_bdb_set_primary_channel_set(mask);
        if (e == EZB_ERR_NONE) {
            step = "secondary mask";
            e = ezb_bdb_set_secondary_channel_set(mask);
        }
        if (e == EZB_ERR_NONE) {
            step = "BDB FORM";
            e = ezb_bdb_start_top_level_commissioning(EZB_BDB_MODE_NETWORK_FORMATION);
        }
        esp_zigbee_lock_release();
        ESP_LOGI(TAG, "formation submission job=%lu ch=%lu step=%s result=0x%04x",
                 (unsigned long)*job, (unsigned long)v, step, (unsigned)e);
        if (e != EZB_ERR_NONE) {
            nh_lock();
            if (nh_radio_pending_end(&z.form_work, *job))
                snprintf(z.note, sizeof z.note, "formation rejected: %s (0x%04x)", step, (unsigned)e);
            nh_unlock();
            snprintf(detail, dl, "%s rejected (0x%04x)%s", step, (unsigned)e,
                     e == EZB_ERR_INV_STATE ? " invalid stack state" : "");
            nh_job_end(*job, NH_JOB_FAILED, NH_CODE_ERROR, detail);
            return NH_CODE_ERROR;
        }
        return NH_CODE_OK;
    }
    if ((!strcmp(op, "PERMIT") && argc == 3) || (!strcmp(op, "CLOSE") && argc == 2)) {
        bool open = !strcmp(op, "PERMIT");
        if (open && !nh_parse_u32(argv[2], &v, 1, 180)) {
            snprintf(detail, dl, "permit-join seconds must be 1-180");
            return NH_CODE_INVALID;
        }
        nh_code_t c = need_ready(true, detail, dl);
        if (c != NH_CODE_OK) return c;
        if (!stack_lock(detail, dl)) return NH_CODE_BUSY;
        ezb_err_t e = open ? ezb_bdb_open_network((uint8_t)v) : ezb_bdb_close_network();
        esp_zigbee_lock_release();
        if (e != EZB_ERR_NONE) {
            snprintf(detail, dl, "stack refused (0x%04x)", (unsigned)e);
            return NH_CODE_ERROR;
        }
        nh_json_begin(&j, b, sizeof b);
        nh_json_str(&j, "t", "zb.permit");
        nh_json_uint(&j, "sec", open ? v : 0);
        nh_json_str(&j, "note", open ? "joining open; closes automatically" : "joining closed");
        nh_json_end(&j);
        nh_out_line(out, b);
        return NH_CODE_OK;
    }
    if (!strcmp(op, "LEAVE") && argc == 2) {
        nh_code_t c = need_ready(false, detail, dl);
        if (c != NH_CODE_OK) return c;
        nh_lock();
        bool busy = g_nh.gov.state != NH_GOV_READY;
        nh_unlock();
        if (busy) {
            snprintf(detail, dl, "radio busy; retry when idle");
            return NH_CODE_BUSY;
        }
        nh_settings_blob_erase("nhzb", "inv");
        nh_json_begin(&j, b, sizeof b);
        nh_json_str(&j, "t", "zb.leave");
        nh_json_str(&j, "note", "zigbee dataset and inventory erased; rebooting in 1 s");
        nh_json_end(&j);
        nh_out_line(out, b);
        esp_timer_start_once(s_leave_timer, 1000 * 1000);
        return NH_CODE_OK;
    }
    if ((!strcmp(op, "ON") || !strcmp(op, "OFF") || !strcmp(op, "TOGGLE")) && argc == 4) {
        if (!nh_parse_hex16(argv[2], &nwk) || !nh_parse_u32(argv[3], &ep, 1, 240)) {
            snprintf(detail, dl, "ZB ON|OFF|TOGGLE <short> <ep>");
            return NH_CODE_INVALID;
        }
        nh_code_t c = need_ready(true, detail, dl);
        if (c != NH_CODE_OK) return c;
        nh_lock();
        bool known = dev_find_nwk(nwk) != NULL;
        nh_unlock();
        if (!known) {
            snprintf(detail, dl, "control is limited to devices in this network's inventory");
            return NH_CODE_DENIED;
        }
        char args[24];
        snprintf(args, sizeof args, "%s 0x%04x ep%lu", op, nwk, (unsigned long)ep);
        c = nh_job_begin("zb.onoff", args, NH_OWNER_ZIGBEE, 12000, true, job);
        if (c != NH_CODE_OK) {
            snprintf(detail, dl, "radio governor");
            return c;
        }
        nh_lock();
        z.ctl_job = *job;
        z.ctl_nwk = nwk;
        z.ctl_ep = (uint8_t)ep;
        nh_unlock();
        if (!stack_lock(detail, dl)) {
            nh_lock();
            z.ctl_job = 0;
            nh_unlock();
            nh_job_end(*job, NH_JOB_FAILED, NH_CODE_BUSY, detail);
            return NH_CODE_BUSY;
        }
        ezb_zcl_on_off_cmd_t cmd = {
            .cmd_ctrl = {.dst_addr = EZB_ADDRESS_SHORT(nwk), .dst_ep = (uint8_t)ep, .src_ep = EP, .dis_default_rsp = false}};
        ezb_err_t e = !strcmp(op, "ON") ? ezb_zcl_on_off_on_cmd_req(&cmd)
                      : !strcmp(op, "OFF") ? ezb_zcl_on_off_off_cmd_req(&cmd)
                                           : ezb_zcl_on_off_toggle_cmd_req(&cmd);
        esp_zigbee_lock_release();
        if (e != EZB_ERR_NONE) {
            nh_lock();
            z.ctl_job = 0;
            nh_unlock();
            snprintf(detail, dl, "command not accepted (0x%04x)", (unsigned)e);
            nh_job_end(*job, NH_JOB_FAILED, NH_CODE_RADIO_FAULT, detail);
            return NH_CODE_RADIO_FAULT;
        }
        /* follow-up read of OnOff (0x0000) confirms the resulting state */
        esp_timer_start_once(s_followup_timer, 1500 * 1000);
        return NH_CODE_OK;
    }
    if (!strcmp(op, "REPORT") && argc == 8) {
        uint16_t cl = 0, attr = 0;
        uint32_t mn = 0, mx = 0;
        if (!nh_parse_hex16(argv[2], &nwk) || !nh_parse_u32(argv[3], &ep, 1, 240) || !nh_parse_hex16(argv[4], &cl) ||
            !nh_parse_hex16(argv[5], &attr) || !nh_parse_u32(argv[6], &mn, 0, 3600) ||
            !nh_parse_u32(argv[7], &mx, 1, 0xfffe) || mx < mn) {
            snprintf(detail, dl, "ZB REPORT <short> <ep> <cluster> <attr> <min 0-3600> <max>=min>");
            return NH_CODE_INVALID;
        }
        nh_code_t c = need_ready(true, detail, dl);
        if (c != NH_CODE_OK) return c;
        nh_lock();
        bool known = dev_find_nwk(nwk) != NULL;
        nh_unlock();
        if (!known) {
            snprintf(detail, dl, "device not in this network's inventory");
            return NH_CODE_DENIED;
        }
        char args[40];
        snprintf(args, sizeof args, "0x%04x ep%lu 0x%04x/0x%04x %lu-%lu", nwk, (unsigned long)ep, cl, attr,
                 (unsigned long)mn, (unsigned long)mx);
        c = nh_job_begin("zb.report", args, NH_OWNER_ZIGBEE, 25000, true, job);
        if (c != NH_CODE_OK) {
            snprintf(detail, dl, "radio governor");
            return c;
        }
        nh_lock();
        z.rep_job = *job;
        z.rep_nwk = nwk;
        z.rep_ep = (uint8_t)ep;
        z.rep_cl = cl;
        z.rep_attr = attr;
        z.rep_min = (uint16_t)mn;
        z.rep_max = (uint16_t)mx;
        z.rep_stage = 1; /* read type -> bind -> configure */
        nh_unlock();
        if (!stack_lock(detail, dl)) {
            nh_lock();
            z.rep_job = 0;
            nh_unlock();
            nh_job_end(*job, NH_JOB_FAILED, NH_CODE_BUSY, detail);
            return NH_CODE_BUSY;
        }
        issue_read_locked(*job, nwk, (uint8_t)ep, cl, &attr, 1);
        esp_zigbee_lock_release();
        return nh_job_running(*job) ? NH_CODE_OK : NH_CODE_RADIO_FAULT;
    }
    if (!strcmp(op, "REMOVE") && argc == 3) {
        uint64_t ieee = 0;
        if (!nh_parse_eui64(argv[2], &ieee)) {
            snprintf(detail, dl, "ZB REMOVE <ieee 16 hex>");
            return NH_CODE_INVALID;
        }
        nh_code_t c = need_ready(true, detail, dl);
        if (c != NH_CODE_OK) return c;
        nh_lock();
        zb_dev_t *d = dev_find_ieee(ieee);
        nwk = d ? d->nwk : 0xffff;
        nh_unlock();
        if (nwk == 0xffff) {
            snprintf(detail, dl, "device not in inventory");
            return NH_CODE_DENIED;
        }
        c = nh_job_begin("zb.remove", argv[2], NH_OWNER_ZIGBEE, 15000, true, job);
        if (c != NH_CODE_OK) {
            snprintf(detail, dl, "radio governor");
            return c;
        }
        nh_lock();
        z.rm_job = *job;
        z.rm_nwk = nwk;
        nh_unlock();
        if (!stack_lock(detail, dl)) {
            nh_job_end(*job, NH_JOB_FAILED, NH_CODE_BUSY, detail);
            return NH_CODE_BUSY;
        }
        ezb_zdo_nwk_mgmt_leave_req_t req = {.dst_nwk_addr = nwk, .cb = leave_cb, .user_ctx = (void *)(uintptr_t)*job};
        eui_set(&req.field.device_addr, ieee);
        req.field.remove_children = false;
        req.field.rejoin = false;
        ezb_err_t e = ezb_zdo_nwk_mgmt_leave_req(&req);
        esp_zigbee_lock_release();
        if (e != EZB_ERR_NONE) {
            snprintf(detail, dl, "leave request not accepted (0x%04x)", (unsigned)e);
            nh_job_end(*job, NH_JOB_FAILED, NH_CODE_RADIO_FAULT, detail);
            return NH_CODE_RADIO_FAULT;
        }
        return NH_CODE_OK;
    }
    snprintf(detail, dl, "ZB FORM|PERMIT|CLOSE|LEAVE|ON|OFF|TOGGLE|REPORT|REMOVE");
    return NH_CODE_INVALID;
}

static nh_code_t zb_list(int argc, char **argv, nh_out_t *out, char *detail, size_t dl)
{
    if (!z.dev) {
        snprintf(detail, dl, "Zigbee inventory unavailable (no memory at boot)");
        return NH_CODE_RADIO_FAULT;
    }
    /* argv[0] == "ZB" */
    const char *what = argv[1];
    uint32_t page = 1;
    if (argc >= 3 && strcmp(what, "DEVICE") && !nh_parse_u32(argv[2], &page, 1, 99)) {
        snprintf(detail, dl, "page must be 1-99");
        return NH_CODE_INVALID;
    }
    char b[NH_JSON_LINE_MAX];
    nh_json_t j;
    if (!strcmp(what, "DEVICES")) {
        unsigned idx = 0, total = 0;
        nh_lock();
        for (int i = 0; i < DEV_MAX; ++i) {
            if (z.dev[i].state == DEV_FREE) continue;
            ++total;
            if (idx++ / 8 + 1 == page) dev_record(out, &z.dev[i]);
        }
        nh_unlock();
        nh_json_begin(&j, b, sizeof b);
        nh_json_str(&j, "t", "page");
        nh_json_uint(&j, "page", page);
        nh_json_uint(&j, "pages", total ? (total + 7) / 8 : 1);
        nh_json_uint(&j, "total", total);
        nh_json_end(&j);
        nh_out_line(out, b);
        return NH_CODE_OK;
    }
    if (!strcmp(what, "DEVICE") && argc == 3) {
        uint16_t nwk;
        if (!nh_parse_hex16(argv[2], &nwk)) {
            snprintf(detail, dl, "MESH ZB DEVICE <short>");
            return NH_CODE_INVALID;
        }
        nh_lock();
        zb_dev_t *d = dev_find_nwk(nwk);
        if (d) {
            dev_record(out, d);
            for (int i = 0; i < d->nep; ++i) {
                ep_record_line(b, sizeof b, d->nwk, &d->eps[i]);
                nh_out_line(out, b);
            }
        }
        nh_unlock();
        if (!d) {
            snprintf(detail, dl, "unknown device");
            return NH_CODE_INVALID;
        }
        return NH_CODE_OK;
    }
    if (!strcmp(what, "NEIGHBORS")) {
        nh_code_t c = need_ready(false, detail, dl);
        if (c != NH_CODE_OK) return c;
        if (!stack_lock(detail, dl)) return NH_CODE_BUSY;
        static const char *types[] = {"zc", "zr", "zed", "?"};
        static const char *rels[] = {"parent", "child", "sibling", "none"};
        ezb_nwk_info_iterator_t it = EZB_NWK_INFO_ITERATOR_INIT;
        ezb_nwk_neighbor_info_t nb;
        unsigned idx = 0;
        while (idx < 64 && ezb_nwk_get_next_neighbor(&it, &nb) == EZB_ERR_NONE) {
            if (idx / 8 + 1 == page) {
                nh_json_begin(&j, b, sizeof b);
                nh_json_str(&j, "t", "zb.nbr");
                nh_json_str(&j, "src", "local");
                nh_json_hex(&j, "ieee", nb.ieee_addr.u64, 16);
                nh_json_hex(&j, "short", nb.short_addr, 4);
                nh_json_str(&j, "type", types[nb.device_type & 3]);
                nh_json_str(&j, "rel", rels[nb.relationship & 3]);
                nh_json_uint(&j, "depth", nb.depth);
                nh_json_uint(&j, "lqi", nb.lqi);
                nh_json_int(&j, "rssi", nb.rssi);
                nh_json_uint(&j, "age", nb.age);
                nh_json_bool(&j, "rxon", nb.rx_on_when_idle);
                nh_json_end(&j);
                nh_out_line(out, b);
            }
            ++idx;
        }
        esp_zigbee_lock_release();
        nh_json_begin(&j, b, sizeof b);
        nh_json_str(&j, "t", "page");
        nh_json_uint(&j, "page", page);
        nh_json_uint(&j, "pages", idx ? (idx + 7) / 8 : 1);
        nh_json_uint(&j, "total", idx);
        nh_json_end(&j);
        nh_out_line(out, b);
        return NH_CODE_OK;
    }
    if (!strcmp(what, "REPORTS")) {
        nh_lock();
        unsigned n = z.rep_count;
        for (unsigned k = (page - 1) * 8; k < n && k < page * 8; ++k) {
            const zb_report_t *r = &z.rep[(z.rep_head + REPORT_MAX - 1 - k) % REPORT_MAX]; /* newest first */
            nh_json_begin(&j, b, sizeof b);
            nh_json_str(&j, "t", "zb.report");
            nh_json_hex(&j, "short", r->nwk, 4);
            nh_json_uint(&j, "ep", r->ep);
            nh_json_hex(&j, "cl", r->cl, 4);
            nh_json_hex(&j, "attr", r->attr, 4);
            nh_json_hex(&j, "type", r->type, 2);
            nh_json_str(&j, "val", r->val);
            nh_json_uint(&j, "age", nh_now_ms() - r->at);
            nh_json_int(&j, "rssi", r->rssi);
            nh_json_uint(&j, "lqi", r->lqi);
            nh_json_end(&j);
            nh_out_line(out, b);
        }
        uint32_t total = z.reports_total;
        nh_unlock();
        nh_json_begin(&j, b, sizeof b);
        nh_json_str(&j, "t", "page");
        nh_json_uint(&j, "page", page);
        nh_json_uint(&j, "pages", n ? (n + 7) / 8 : 1);
        nh_json_uint(&j, "total", total);
        nh_json_end(&j);
        nh_out_line(out, b);
        return NH_CODE_OK;
    }
    snprintf(detail, dl, "MESH ZB DEVICES|DEVICE <short>|NEIGHBORS|REPORTS [page]");
    return NH_CODE_INVALID;
}

static void state_record(nh_out_t *out)
{
    char b[NH_JSON_LINE_MAX];
    nh_json_t j;
    nh_lock();
    unsigned joined = 0;
    for (int i = 0; z.dev && i < DEV_MAX; ++i) joined += z.dev[i].state == DEV_JOINED;
    uint32_t elapsed = (nh_now_ms() - z.permit_at) / 1000;
    unsigned permit = z.permit > elapsed ? z.permit - elapsed : 0;
    nh_json_begin(&j, b, sizeof b);
    nh_json_str(&j, "t", "zb.state");
    nh_json_str(&j, "stack", z.fault ? "fault" : z.ready ? "ready" : "init");
    nh_json_str(&j, "role", "zc");
    nh_json_str(&j, "net", z.form_work.job ? "forming" : z.formed ? "formed" : "none");
    if (z.formed) {
        nh_json_uint(&j, "ch", z.ch);
        nh_json_hex(&j, "pan", z.pan, 4);
        nh_json_hex(&j, "xpan", z.xpan, 16);
        nh_json_hex(&j, "short", z.nwk, 4);
    }
    nh_json_hex(&j, "ieee", z.ieee, 16);
    nh_json_uint(&j, "permit", permit);
    nh_json_uint(&j, "devices", joined);
    nh_json_uint(&j, "reports", z.reports_total);
    nh_json_str(&j, "note", z.note);
    nh_json_end(&j);
    nh_unlock();
    nh_out_line(out, b);
}

static void legacy_status(nh_out_t *out)
{
    nh_lock();
    unsigned joined = 0;
    for (int i = 0; z.dev && i < DEV_MAX; ++i) joined += z.dev[i].state == DEV_JOINED;
    const char *st = z.fault ? "FAULT" : z.ready ? "READY" : "INITIALIZING";
    nh_out_linef(out, "ZB_STATE=%s", st);
    nh_out_line(out, "ZB_ROLE=COORDINATOR");
    nh_out_linef(out, "ZB_CHANNEL=%u", z.formed ? z.ch : 0);
    nh_out_linef(out, "ZB_PAN=0x%04x", z.formed ? z.pan : 0);
    nh_out_linef(out, "ZB_JOINED=%s", z.formed ? "YES" : "NO");
    nh_out_linef(out, "ZB_DEVICES=%u", joined);
    nh_out_linef(out, "ZB_NOTE=%s", z.note[0] ? z.note : "n/a");
    nh_unlock();
}

static void legacy_scan(nh_out_t *out)
{
    uint32_t job = 0;
    char detail[64] = "";
    nh_code_t c = start_scan(false, &job, detail, sizeof detail);
    if (c != NH_CODE_OK) {
        nh_out_linef(out, "ERR %s: %s", nh_code_name(c), detail);
        return;
    }
    for (int i = 0; i < 200 && nh_job_running(job); ++i) vTaskDelay(pdMS_TO_TICKS(100));
    nh_lock();
    nh_job_t *j = nh_jobs_find(&g_nh.jobs, job);
    if (j) {
        for (uint16_t i = 0; i < j->nrec; ++i) nh_out_linef(out, "ZB_NET=%s", nh_job_rec(j, i));
        nh_out_linef(out, "ZB_SCAN=%s %u", j->state == NH_JOB_DONE ? "COMPLETE" : "INCOMPLETE", j->nrec);
        nh_out_line(out, "ZB_SCAN_MODE=ACTIVE (beacon requests transmitted)");
    }
    nh_unlock();
}

static void zb_abort(uint32_t job)
{
    /* Host job timeout/cancel is not SDK completion. Keep scan and formation
     * tokens quarantined until their matching callbacks; no time-based reuse.
     * Other ZDO/ZCL replies are ignored after their job ends. */
    nh_lock();
    if (z.iv_job == job) z.iv_job = 0;
    if (z.read_job == job) z.read_job = 0;
    if (z.nbr_job == job) z.nbr_job = 0;
    bool scan_abandoned = nh_radio_pending_abandon(&z.scan_work, job);
    if (scan_abandoned) snprintf(z.note, sizeof z.note, "scan job ended; SDK completion pending");
    if (z.ctl_job == job) z.ctl_job = 0;
    if (z.rep_job == job) { z.rep_job = 0; z.rep_stage = 0; }
    if (z.rm_job == job) z.rm_job = 0;
    bool form_abandoned = nh_radio_pending_abandon(&z.form_work, job);
    if (form_abandoned) snprintf(z.note, sizeof z.note, "FORM job ended; SDK completion pending");
    nh_unlock();
    if (scan_abandoned || form_abandoned)
        ESP_LOGW(TAG, "%s job=%lu ended before SDK completion", scan_abandoned ? "scan" : "FORM", (unsigned long)job);
}

static const nh_engine_t s_engine = {
    .proto = "zb",
    .features = "zb.status zb.scan zb.energy zb.form zb.permit zb.leave zb.devices zb.interview zb.read "
                "zb.onoff zb.report zb.neighbors zb.mgmt_lqi zb.remove",
    .state = state_record,
    .legacy_status = legacy_status,
    .start = zb_start,
    .mutate = zb_mutate,
    .list = zb_list,
    .abort = zb_abort,
    .legacy_scan = legacy_scan,
    .local = NULL,
};

const nh_engine_t *nh_engine = &s_engine;

static void persist_timer_cb(void *arg)
{
    persist_cb(arg);
}

static esp_err_t create_device(void)
{
    ezb_af_device_desc_t dev = ezb_af_create_device_desc();
    ezb_zha_custom_gateway_config_t cfg = EZB_ZHA_CUSTOM_GATEWAY_CONFIG();
    ezb_af_ep_desc_t ep = ezb_zha_create_custom_gateway(EP, &cfg);
    ezb_zcl_cluster_desc_t basic = ezb_af_endpoint_get_cluster_desc(ep, EZB_ZCL_CLUSTER_ID_BASIC, EZB_ZCL_CLUSTER_SERVER);
    ezb_zcl_basic_cluster_desc_add_attr(basic, EZB_ZCL_ATTR_BASIC_MANUFACTURER_NAME_ID, (void *)"\x0b" "NIGHT HERON");
    ezb_zcl_basic_cluster_desc_add_attr(basic, EZB_ZCL_ATTR_BASIC_MODEL_IDENTIFIER_ID, (void *)"\x0c" "SENTINEL-ZC1");
    /* client clusters so responses and reports for common device types are
     * routed to this endpoint */
    ezb_af_endpoint_add_cluster_desc(ep, ezb_zcl_basic_create_cluster_desc(NULL, EZB_ZCL_CLUSTER_CLIENT));
    ezb_af_endpoint_add_cluster_desc(ep, ezb_zcl_power_config_create_cluster_desc(NULL, EZB_ZCL_CLUSTER_CLIENT));
    ezb_af_endpoint_add_cluster_desc(ep, ezb_zcl_on_off_create_cluster_desc(NULL, EZB_ZCL_CLUSTER_CLIENT));
    ezb_af_endpoint_add_cluster_desc(ep, ezb_zcl_level_create_cluster_desc(NULL, EZB_ZCL_CLUSTER_CLIENT));
    ezb_af_endpoint_add_cluster_desc(ep, ezb_zcl_color_control_create_cluster_desc(NULL, EZB_ZCL_CLUSTER_CLIENT));
    ezb_af_endpoint_add_cluster_desc(ep, ezb_zcl_temperature_measurement_create_cluster_desc(NULL, EZB_ZCL_CLUSTER_CLIENT));
    ezb_af_endpoint_add_cluster_desc(ep, ezb_zcl_rel_humidity_measurement_create_cluster_desc(NULL, EZB_ZCL_CLUSTER_CLIENT));
    ezb_af_endpoint_add_cluster_desc(ep, ezb_zcl_pressure_measurement_create_cluster_desc(NULL, EZB_ZCL_CLUSTER_CLIENT));
    ezb_af_endpoint_add_cluster_desc(ep, ezb_zcl_illuminance_measurement_create_cluster_desc(NULL, EZB_ZCL_CLUSTER_CLIENT));
    ezb_af_endpoint_add_cluster_desc(ep, ezb_zcl_occupancy_sensing_create_cluster_desc(NULL, EZB_ZCL_CLUSTER_CLIENT));
    ezb_af_endpoint_add_cluster_desc(ep, ezb_zcl_ias_zone_create_cluster_desc(NULL, EZB_ZCL_CLUSTER_CLIENT));
    ezb_af_endpoint_add_cluster_desc(ep, ezb_zcl_electrical_measurement_create_cluster_desc(NULL, EZB_ZCL_CLUSTER_CLIENT));
    ezb_af_endpoint_add_cluster_desc(ep, ezb_zcl_metering_create_cluster_desc(NULL, EZB_ZCL_CLUSTER_CLIENT));
    ezb_af_endpoint_add_cluster_desc(ep, ezb_zcl_thermostat_create_cluster_desc(NULL, EZB_ZCL_CLUSTER_CLIENT));
    ezb_af_endpoint_add_cluster_desc(ep, ezb_zcl_window_covering_create_cluster_desc(NULL, EZB_ZCL_CLUSTER_CLIENT));
    ESP_RETURN_ON_ERROR(ezb_af_device_add_endpoint_desc(dev, ep), TAG, "add endpoint");
    ESP_RETURN_ON_ERROR(ezb_af_device_desc_register(dev), TAG, "register device");
    ezb_zcl_core_action_handler_register(zcl_action);
    return ESP_OK;
}

static void zigbee_task(void *arg)
{
    (void)arg;
    esp_zigbee_config_t cfg = {
        .device_config =
            {
                .device_type = EZB_NWK_DEVICE_TYPE_COORDINATOR,
                .install_code_policy = false,
                .zczr_config = {.max_children = 16},
            },
        .platform_config =
            {
                .storage_partition_name = "zbstore",
                .radio_config = {.radio_mode = ESP_ZIGBEE_RADIO_MODE_NATIVE},
            },
    };
    esp_err_t err = esp_zigbee_init(&cfg);
    if (err == ESP_OK) {
        ezb_aps_secur_enable_distributed_security(false);
        ezb_err_t e = ezb_bdb_set_primary_channel_set(ALL_CHANNELS);
        if (e == EZB_ERR_NONE) e = ezb_bdb_set_secondary_channel_set(ALL_CHANNELS);
        if (e != EZB_ERR_NONE) {
            ESP_LOGE(TAG, "BDB channel configuration rejected: 0x%04x", (unsigned)e);
            err = esp_zigbee_err_to_esp(e);
        } else {
            ezb_app_signal_add_handler(signal_handler);
            err = create_device();
        }
    }
    if (err == ESP_OK) err = esp_zigbee_start(false);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "zigbee start failed: %s", esp_err_to_name(err));
        nh_lock();
        z.fault = true;
        snprintf(z.note, sizeof z.note, "stack start failed: %s", esp_err_to_name(err));
        nh_gov_fault(&g_nh.gov, "zigbee stack start failed", nh_now_ms());
        nh_unlock();
        vTaskDelete(NULL);
        return;
    }
    nh_lock();
    z.stack_started = true;
    nh_unlock();
    esp_zigbee_launch_mainloop();
    esp_zigbee_deinit();
    vTaskDelete(NULL);
}

void nh_engine_init(void)
{
    z.dev = nh_job_alloc(sizeof(zb_dev_t) * DEV_MAX);
    if (!z.dev) {
        nh_lock();
        z.fault = true;
        snprintf(z.note, sizeof z.note, "no memory for inventory");
        nh_gov_fault(&g_nh.gov, "no memory for inventory", nh_now_ms());
        nh_unlock();
        return;
    }
    memset(z.dev, 0, sizeof(zb_dev_t) * DEV_MAX);
    if (!nh_settings_storage_ready("zbstore")) {
        /* The stack would abort() on an uninitialized storage partition. */
        nh_lock();
        z.fault = true;
        snprintf(z.note, sizeof z.note, "zbstore unreadable; stack not started");
        nh_gov_fault(&g_nh.gov, "zbstore unreadable", nh_now_ms());
        nh_unlock();
        ESP_LOGE(TAG, "zbstore not initialized; Zigbee stack not started");
        return;
    }
    snprintf(z.note, sizeof z.note, "starting");
    const esp_timer_create_args_t a1 = {.callback = persist_timer_cb, .name = "zb_persist"};
    const esp_timer_create_args_t a2 = {.callback = retry_timer_cb, .name = "zb_retry"};
    const esp_timer_create_args_t a3 = {.callback = followup_timer_cb, .name = "zb_followup"};
    const esp_timer_create_args_t a4 = {.callback = leave_timer_cb, .name = "zb_leave"};
    const esp_timer_create_args_t a5 = {.callback = interview_timer_cb, .name = "zb_interview"};
    esp_timer_create(&a1, &s_persist_timer);
    esp_timer_create(&a2, &s_retry_timer);
    esp_timer_create(&a3, &s_followup_timer);
    esp_timer_create(&a4, &s_leave_timer);
    esp_timer_create(&a5, &s_interview_timer);
    inventory_restore();
    xTaskCreate(zigbee_task, "Zigbee_main", 8192, NULL, 5, NULL);
}
