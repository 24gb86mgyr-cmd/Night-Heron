/*
 * Night Heron SENTINEL mesh firmware - Thread engine.
 *
 * Native OpenThread (ESP-IDF, FTD) on the ESP32-C5 802.15.4 radio. Thread is
 * an IPv6 mesh: attachment (role child/router/leader) is reported separately
 * from successful application exchange (TH PING / TH SERVICE). Leader is not
 * a Border Router; this node is not a Border Router at all.
 *
 * Secrets: the network key, PSKc and full dataset never leave the device. A
 * dataset is created here (TH FORM) or provisioned over the local USB console
 * (TH DATASET SET); status reports only name, channel, PAN and extended PAN.
 *
 * Concurrency: OpenThread API calls hold esp_openthread_lock; OpenThread
 * callbacks run on the OpenThread task with that lock held. Engine state is
 * guarded by the app lock, which is never held while acquiring the OT lock.
 */
#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#include "esp_log.h"
#include "esp_openthread.h"
#include "esp_openthread_lock.h"
#include "esp_openthread_types.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "esp_vfs_eventfd.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nh_app.h"
#include "nh_jobs_api.h"
#include "nh_json.h"
#include "nh_proto.h"
#include "nh_settings.h"
#include "openthread/dataset.h"
#include "openthread/dataset_ftd.h"
#include "openthread/instance.h"
#include "openthread/ip6.h"
#include "openthread/link.h"
#include "openthread/message.h"
#include "openthread/ping_sender.h"
#include "openthread/thread.h"
#include "openthread/thread_ftd.h"
#include "openthread/udp.h"

static const char *TAG = "nh_th";

#define ALL_CHANNELS  0x07FFF800u
#define ECHO_PORT     61631
#define LOCK_TICKS    pdMS_TO_TICKS(1500)

static struct {
    bool     ready;
    bool     fault;
    uint8_t  role;
    uint32_t role_changes;
    uint32_t attach_job;  /* TH FORM / TH JOIN waiting for attachment */
    uint32_t scan_job;
    bool     scan_ed;
    uint32_t ping_job;
    uint32_t svc_job;
    uint32_t svc_nonce;
    uint32_t svc_sent_at;
    uint32_t echo_served;
    char     note[64];
} t;

static otUdpSocket s_sock;
static bool s_sock_open;
static esp_timer_handle_t s_svc_timer;

static otInstance *ot(void)
{
    return esp_openthread_get_instance();
}

static bool ot_lock(char *detail, size_t dl)
{
    if (esp_openthread_lock_acquire(LOCK_TICKS)) return true;
    if (detail) snprintf(detail, dl, "openthread busy");
    return false;
}

static const char *role_name(otDeviceRole r)
{
    return otThreadDeviceRoleToString(r);
}

static void hex_bytes(const uint8_t *b, size_t n, char *out)
{
    for (size_t i = 0; i < n; ++i) sprintf(out + 2 * i, "%02x", b[i]);
    out[2 * n] = 0;
}

/* ---- UDP echo service (application-level exchange) ---------------------- */

static void udp_rx(void *ctx, otMessage *msg, const otMessageInfo *info)
{
    (void)ctx;
    char buf[24] = {0};
    uint16_t len = otMessageGetLength(msg) - otMessageGetOffset(msg);
    if (len >= sizeof buf) len = sizeof buf - 1;
    otMessageRead(msg, otMessageGetOffset(msg), buf, len);
    buf[len] = 0;
    if (!strncmp(buf, "NHE1 ", 5) && len == 13) {
        /* request: echo it back as a reply */
        otMessage *r = otUdpNewMessage(ot(), NULL);
        if (!r) return;
        char rep[14];
        memcpy(rep, "NHR1 ", 5);
        memcpy(rep + 5, buf + 5, 8);
        if (otMessageAppend(r, rep, 13) != OT_ERROR_NONE) {
            otMessageFree(r);
            return;
        }
        otMessageInfo mi = {0};
        mi.mPeerAddr = info->mPeerAddr;
        mi.mPeerPort = info->mPeerPort;
        if (otUdpSend(ot(), &s_sock, r, &mi) != OT_ERROR_NONE) otMessageFree(r);
        nh_lock();
        ++t.echo_served;
        nh_unlock();
        return;
    }
    if (!strncmp(buf, "NHR1 ", 5) && len == 13) {
        char want[9];
        nh_lock();
        snprintf(want, sizeof want, "%08lx", (unsigned long)t.svc_nonce);
        uint32_t job = t.svc_job;
        uint32_t rtt = nh_now_ms() - t.svc_sent_at;
        bool match = job && !strncmp(buf + 5, want, 8);
        if (match) t.svc_job = 0;
        nh_unlock();
        if (!match) return;
        esp_timer_stop(s_svc_timer);
        char peer[OT_IP6_ADDRESS_STRING_SIZE], b[NH_JSON_LINE_MAX];
        otIp6AddressToString(&info->mPeerAddr, peer, sizeof peer);
        nh_json_t j;
        nh_json_begin(&j, b, sizeof b);
        nh_json_str(&j, "t", "th.svc");
        nh_json_str(&j, "dst", peer);
        nh_json_uint(&j, "port", ECHO_PORT);
        nh_json_bool(&j, "echo", true);
        nh_json_uint(&j, "rtt", rtt);
        nh_json_end(&j);
        nh_job_add(job, b);
        nh_job_end(job, NH_JOB_DONE, NH_CODE_OK, "UDP application exchange completed");
    }
}

static void ensure_socket_locked(void)
{
    if (s_sock_open || !otIp6IsEnabled(ot())) return;
    memset(&s_sock, 0, sizeof s_sock);
    if (otUdpOpen(ot(), &s_sock, udp_rx, NULL) != OT_ERROR_NONE) return;
    otSockAddr a = {0};
    a.mPort = ECHO_PORT;
    if (otUdpBind(ot(), &s_sock, &a, OT_NETIF_THREAD_INTERNAL) != OT_ERROR_NONE) {
        otUdpClose(ot(), &s_sock);
        return;
    }
    s_sock_open = true;
}

static void svc_timeout_cb(void *arg)
{
    (void)arg;
    nh_lock();
    uint32_t job = t.svc_job;
    t.svc_job = 0;
    nh_unlock();
    if (job) nh_job_end(job, NH_JOB_FAILED, NH_CODE_TIMEOUT, "no echo (attached does not mean reachable)");
}

/* ---- state ---------------------------------------------------------------- */

static void attached_record(uint32_t job)
{
    char b[NH_JSON_LINE_MAX], xp[17];
    nh_json_t j;
    /* called on the OT task (lock held) */
    const otExtendedPanId *x = otThreadGetExtendedPanId(ot());
    hex_bytes(x->m8, 8, xp);
    nh_json_begin(&j, b, sizeof b);
    nh_json_str(&j, "t", "th.attached");
    nh_json_str(&j, "role", role_name(otThreadGetDeviceRole(ot())));
    nh_json_str(&j, "name", otThreadGetNetworkName(ot()));
    nh_json_uint(&j, "ch", otLinkGetChannel(ot()));
    nh_json_hex(&j, "pan", otLinkGetPanId(ot()), 4);
    nh_json_str(&j, "xpan", xp);
    nh_json_hex(&j, "rloc", otThreadGetRloc16(ot()), 4);
    nh_json_end(&j);
    nh_job_add(job, b);
}

static void state_changed(otChangedFlags flags, void *ctx)
{
    (void)ctx;
    if (!(flags & (OT_CHANGED_THREAD_ROLE | OT_CHANGED_IP6_ADDRESS_ADDED))) return;
    otDeviceRole role = otThreadGetDeviceRole(ot());
    ensure_socket_locked();
    nh_lock();
    t.role = (uint8_t)role;
    ++t.role_changes;
    uint32_t job = (role >= OT_DEVICE_ROLE_CHILD) ? t.attach_job : 0;
    if (job) t.attach_job = 0;
    nh_unlock();
    if (job) {
        attached_record(job);
        nh_job_end(job, NH_JOB_DONE, NH_CODE_OK, "attached");
    }
    ESP_LOGI(TAG, "role %s", role_name(role));
}

static void state_record(nh_out_t *out)
{
    char b[NH_JSON_LINE_MAX], xp[17] = "", ext[17] = "";
    nh_json_t j;
    nh_lock();
    bool ready = t.ready, fault = t.fault;
    uint32_t changes = t.role_changes, served = t.echo_served;
    char note[64];
    snprintf(note, sizeof note, "%s", t.note);
    nh_unlock();
    nh_json_begin(&j, b, sizeof b);
    nh_json_str(&j, "t", "th.state");
    nh_json_str(&j, "stack", fault ? "fault" : ready ? "ready" : "init");
    if (ready && ot_lock(NULL, 0)) {
        otDeviceRole role = otThreadGetDeviceRole(ot());
        bool ds = otDatasetIsCommissioned(ot());
        nh_json_str(&j, "role", role_name(role));
        nh_json_bool(&j, "dataset", ds);
        nh_json_bool(&j, "ifup", otIp6IsEnabled(ot()));
        hex_bytes(otLinkGetExtendedAddress(ot())->m8, 8, ext);
        nh_json_str(&j, "ext", ext);
        if (ds) {
            hex_bytes(otThreadGetExtendedPanId(ot())->m8, 8, xp);
            nh_json_str(&j, "name", otThreadGetNetworkName(ot()));
            nh_json_uint(&j, "ch", otLinkGetChannel(ot()));
            nh_json_hex(&j, "pan", otLinkGetPanId(ot()), 4);
            nh_json_str(&j, "xpan", xp);
        }
        if (role >= OT_DEVICE_ROLE_CHILD) {
            nh_json_hex(&j, "rloc", otThreadGetRloc16(ot()), 4);
            nh_json_hex(&j, "partition", otThreadGetPartitionId(ot()), 8);
            nh_json_uint(&j, "leader_id", otThreadGetLeaderRouterId(ot()));
        }
        esp_openthread_lock_release();
    }
    nh_json_bool(&j, "br", false);
    nh_json_uint(&j, "role_changes", changes);
    nh_json_uint(&j, "echo_served", served);
    if (note[0]) nh_json_str(&j, "note", note);
    nh_json_end(&j);
    nh_out_line(out, b);
}

static void legacy_status(nh_out_t *out)
{
    nh_out_line(out, "ZB_STATE=UNSUPPORTED");
    nh_out_line(out, "ZB_ROLE=NONE");
    nh_out_line(out, "ZB_NOTE=thread profile: use MESH STATUS for Thread state");
}

/* ---- scans ------------------------------------------------------------------ */

static void discover_cb(otActiveScanResult *r, void *ctx)
{
    uint32_t job = (uint32_t)(uintptr_t)ctx;
    if (!r) {
        uint16_t n = nh_job_records(job);
        nh_lock();
        if (t.scan_job == job) t.scan_job = 0;
        nh_unlock();
        char d[48];
        snprintf(d, sizeof d, "%u MLE discovery response(s)", n);
        nh_job_end(job, NH_JOB_DONE, NH_CODE_OK, d);
        return;
    }
    if (nh_job_cancelled(job)) return;
    char b[NH_JSON_LINE_MAX], xp[17], ext[17], name[OT_NETWORK_NAME_MAX_SIZE + 1];
    hex_bytes(r->mExtendedPanId.m8, 8, xp);
    hex_bytes(r->mExtAddress.m8, 8, ext);
    snprintf(name, sizeof name, "%s", r->mNetworkName.m8);
    nh_json_t j;
    nh_json_begin(&j, b, sizeof b);
    nh_json_str(&j, "t", "th.net");
    nh_json_str(&j, "src", r->mDiscover ? "mle_discover" : "beacon");
    nh_json_str(&j, "name", name);
    nh_json_str(&j, "xpan", xp);
    nh_json_hex(&j, "pan", r->mPanId, 4);
    nh_json_uint(&j, "ch", r->mChannel);
    nh_json_int(&j, "rssi", r->mRssi);
    nh_json_uint(&j, "lqi", r->mLqi);
    nh_json_str(&j, "ext", ext);
    nh_json_uint(&j, "ver", r->mVersion);
    nh_json_bool(&j, "native_comm", r->mIsNative);
    if (nh_json_end(&j)) nh_job_add(job, b);
}

static void energy_cb(otEnergyScanResult *r, void *ctx)
{
    uint32_t job = (uint32_t)(uintptr_t)ctx;
    if (!r) {
        nh_lock();
        if (t.scan_job == job) t.scan_job = 0;
        nh_unlock();
        nh_job_end(job, NH_JOB_DONE, NH_CODE_OK, "energy scan: receive only, no frames sent");
        return;
    }
    if (nh_job_cancelled(job)) return;
    char b[96];
    nh_json_t j;
    nh_json_begin(&j, b, sizeof b);
    nh_json_str(&j, "t", "th.ed");
    nh_json_uint(&j, "ch", r->mChannel);
    nh_json_int(&j, "max_rssi", r->mMaxRssi);
    if (nh_json_end(&j)) nh_job_add(job, b);
}

static nh_code_t need_ready(char *detail, size_t dl)
{
    nh_lock();
    bool ready = t.ready, fault = t.fault;
    nh_unlock();
    if (fault) {
        snprintf(detail, dl, "openthread fault");
        return NH_CODE_RADIO_FAULT;
    }
    if (!ready) {
        snprintf(detail, dl, "openthread initializing");
        return NH_CODE_BUSY;
    }
    return NH_CODE_OK;
}

static nh_code_t start_scan(bool ed, uint32_t *job, char *detail, size_t dl)
{
    nh_code_t c = need_ready(detail, dl);
    if (c != NH_CODE_OK) return c;
    c = nh_job_begin(ed ? "th.energy" : "th.scan", ed ? "ch 11-26" : "mle discovery ch 11-26", NH_OWNER_THREAD,
                     25000, false, job);
    if (c != NH_CODE_OK) {
        snprintf(detail, dl, "radio governor");
        return c;
    }
    if (!ot_lock(detail, dl)) {
        nh_job_end(*job, NH_JOB_FAILED, NH_CODE_BUSY, detail);
        return NH_CODE_BUSY;
    }
    nh_lock();
    t.scan_job = *job;
    t.scan_ed = ed;
    nh_unlock();
    otError e;
    if (ed) {
        e = otLinkEnergyScan(ot(), ALL_CHANNELS, 200, energy_cb, (void *)(uintptr_t)*job);
    } else {
        /* MLE discovery needs the IPv6 interface up; that does not attach */
        if (!otIp6IsEnabled(ot())) otIp6SetEnabled(ot(), true);
        ensure_socket_locked();
        e = otThreadDiscover(ot(), ALL_CHANNELS, 0xffff, false, false, discover_cb, (void *)(uintptr_t)*job);
    }
    esp_openthread_lock_release();
    if (e != OT_ERROR_NONE) {
        nh_lock();
        t.scan_job = 0;
        nh_unlock();
        snprintf(detail, dl, "%s not accepted: %s", ed ? "energy scan" : "discovery", otThreadErrorToString(e));
        nh_job_end(*job, NH_JOB_FAILED, e == OT_ERROR_BUSY ? NH_CODE_BUSY : NH_CODE_RADIO_FAULT, detail);
        return e == OT_ERROR_BUSY ? NH_CODE_BUSY : NH_CODE_RADIO_FAULT;
    }
    return NH_CODE_OK;
}

/* ---- ping ------------------------------------------------------------------- */

static void ping_reply(const otPingSenderReply *r, void *ctx)
{
    uint32_t job = (uint32_t)(uintptr_t)ctx;
    char a[OT_IP6_ADDRESS_STRING_SIZE], b[NH_JSON_LINE_MAX];
    otIp6AddressToString(&r->mSenderAddress, a, sizeof a);
    nh_json_t j;
    nh_json_begin(&j, b, sizeof b);
    nh_json_str(&j, "t", "th.ping");
    nh_json_str(&j, "from", a);
    nh_json_uint(&j, "seq", r->mSequenceNumber);
    nh_json_uint(&j, "rtt", r->mRoundTripTime);
    nh_json_uint(&j, "hops_left", r->mHopLimit);
    nh_json_uint(&j, "bytes", r->mSize);
    nh_json_end(&j);
    nh_job_add(job, b);
}

static void ping_stats(const otPingSenderStatistics *s, void *ctx)
{
    uint32_t job = (uint32_t)(uintptr_t)ctx;
    char b[NH_JSON_LINE_MAX];
    nh_json_t j;
    nh_json_begin(&j, b, sizeof b);
    nh_json_str(&j, "t", "th.pingsum");
    nh_json_uint(&j, "sent", s->mSentCount);
    nh_json_uint(&j, "recv", s->mReceivedCount);
    if (s->mReceivedCount) {
        nh_json_uint(&j, "min", s->mMinRoundTripTime);
        nh_json_uint(&j, "avg", s->mTotalRoundTripTime / s->mReceivedCount);
        nh_json_uint(&j, "max", s->mMaxRoundTripTime);
    }
    nh_json_end(&j);
    nh_job_add(job, b);
    nh_lock();
    if (t.ping_job == job) t.ping_job = 0;
    nh_unlock();
    bool all = s->mReceivedCount == s->mSentCount && s->mSentCount;
    nh_job_end(job, s->mReceivedCount ? NH_JOB_DONE : NH_JOB_FAILED,
               all ? NH_CODE_OK : s->mReceivedCount ? NH_CODE_PARTIAL : NH_CODE_TIMEOUT,
               s->mReceivedCount ? "ICMPv6 echo replies received" : "no ICMPv6 echo reply");
}

static nh_code_t need_attached(char *detail, size_t dl)
{
    nh_code_t c = need_ready(detail, dl);
    if (c != NH_CODE_OK) return c;
    nh_lock();
    uint8_t role = t.role;
    nh_unlock();
    if (role < OT_DEVICE_ROLE_CHILD) {
        snprintf(detail, dl, "not attached to a Thread network");
        return NH_CODE_INVALID;
    }
    return NH_CODE_OK;
}

static nh_code_t start_ping(const char *addr, uint32_t count, uint32_t *job, char *detail, size_t dl)
{
    nh_code_t c = need_attached(detail, dl);
    if (c != NH_CODE_OK) return c;
    otPingSenderConfig cfg;
    memset(&cfg, 0, sizeof cfg);
    if (otIp6AddressFromString(addr, &cfg.mDestination) != OT_ERROR_NONE) {
        snprintf(detail, dl, "invalid IPv6 address");
        return NH_CODE_INVALID;
    }
    c = nh_job_begin("th.ping", addr, NH_OWNER_THREAD, 5000 + count * 1500, false, job);
    if (c != NH_CODE_OK) {
        snprintf(detail, dl, "radio governor");
        return c;
    }
    nh_lock();
    t.ping_job = *job;
    nh_unlock();
    cfg.mReplyCallback = ping_reply;
    cfg.mStatisticsCallback = ping_stats;
    cfg.mCallbackContext = (void *)(uintptr_t)*job;
    cfg.mSize = 16;
    cfg.mCount = (uint16_t)count;
    cfg.mInterval = 1000;
    cfg.mTimeout = 3000;
    if (!ot_lock(detail, dl)) {
        nh_job_end(*job, NH_JOB_FAILED, NH_CODE_BUSY, detail);
        return NH_CODE_BUSY;
    }
    otError e = otPingSenderPing(ot(), &cfg);
    esp_openthread_lock_release();
    if (e != OT_ERROR_NONE) {
        snprintf(detail, dl, "ping not accepted: %s", otThreadErrorToString(e));
        nh_job_end(*job, NH_JOB_FAILED, NH_CODE_ERROR, detail);
        return NH_CODE_ERROR;
    }
    return NH_CODE_OK;
}

static nh_code_t start_service(const char *addr, uint32_t *job, char *detail, size_t dl)
{
    nh_code_t c = need_attached(detail, dl);
    if (c != NH_CODE_OK) return c;
    otMessageInfo mi;
    memset(&mi, 0, sizeof mi);
    if (otIp6AddressFromString(addr, &mi.mPeerAddr) != OT_ERROR_NONE) {
        snprintf(detail, dl, "invalid IPv6 address");
        return NH_CODE_INVALID;
    }
    mi.mPeerPort = ECHO_PORT;
    c = nh_job_begin("th.service", addr, NH_OWNER_THREAD, 8000, false, job);
    if (c != NH_CODE_OK) {
        snprintf(detail, dl, "radio governor");
        return c;
    }
    uint32_t nonce = esp_random();
    char payload[14];
    snprintf(payload, sizeof payload, "NHE1 %08lx", (unsigned long)nonce);
    nh_lock();
    t.svc_job = *job;
    t.svc_nonce = nonce;
    t.svc_sent_at = nh_now_ms();
    nh_unlock();
    if (!ot_lock(detail, dl)) {
        nh_job_end(*job, NH_JOB_FAILED, NH_CODE_BUSY, detail);
        return NH_CODE_BUSY;
    }
    ensure_socket_locked();
    otError e = OT_ERROR_INVALID_STATE;
    otMessage *m = s_sock_open ? otUdpNewMessage(ot(), NULL) : NULL;
    if (m) {
        e = otMessageAppend(m, payload, 13);
        if (e == OT_ERROR_NONE) e = otUdpSend(ot(), &s_sock, m, &mi);
        if (e != OT_ERROR_NONE) otMessageFree(m);
    }
    esp_openthread_lock_release();
    if (e != OT_ERROR_NONE) {
        nh_lock();
        t.svc_job = 0;
        nh_unlock();
        snprintf(detail, dl, "UDP send failed: %s", otThreadErrorToString(e));
        nh_job_end(*job, NH_JOB_FAILED, NH_CODE_ERROR, detail);
        return NH_CODE_ERROR;
    }
    esp_timer_start_once(s_svc_timer, 5 * 1000 * 1000);
    return NH_CODE_OK;
}

/* A cancelled or timed-out scan keeps running in OpenThread until it
 * completes; nothing else may use the radio until it has. */
static bool scan_still_running(char *detail, size_t dl)
{
    nh_lock();
    bool ready = t.ready;
    nh_unlock();
    if (!ready) return false;
    if (!ot_lock(detail, dl)) return true;
    bool busy = otThreadIsDiscoverInProgress(ot()) || otLinkIsEnergyScanInProgress(ot());
    esp_openthread_lock_release();
    if (busy) snprintf(detail, dl, "previous scan still completing");
    return busy;
}

static nh_code_t th_start(int argc, char **argv, uint32_t *job, char *detail, size_t dl)
{
    if (scan_still_running(detail, dl)) return NH_CODE_BUSY;
    const char *op = argv[1];
    if (!strcmp(op, "SCAN") && argc == 2) return start_scan(false, job, detail, dl);
    if (!strcmp(op, "ENERGY") && argc == 2) return start_scan(true, job, detail, dl);
    if (!strcmp(op, "PING") && (argc == 3 || argc == 4)) {
        uint32_t count = 3;
        if (argc == 4 && !nh_parse_u32(argv[3], &count, 1, 10)) {
            snprintf(detail, dl, "count 1-10");
            return NH_CODE_INVALID;
        }
        return start_ping(argv[2], count, job, detail, dl);
    }
    if (!strcmp(op, "SERVICE") && argc == 3) return start_service(argv[2], job, detail, dl);
    snprintf(detail, dl, "TH SCAN|ENERGY|PING <ipv6> [1-10]|SERVICE <ipv6>");
    return NH_CODE_INVALID;
}

/* ---- mutations ---------------------------------------------------------------- */

static nh_code_t attach(const char *op, const char *args, bool create, uint32_t ch, uint32_t *job, char *detail,
                        size_t dl)
{
    nh_code_t c = need_ready(detail, dl);
    if (c != NH_CODE_OK) return c;
    c = nh_job_begin(op, args, NH_OWNER_THREAD, create ? 30000 : 90000, true, job);
    if (c != NH_CODE_OK) {
        snprintf(detail, dl, "radio governor");
        return c;
    }
    if (!ot_lock(detail, dl)) {
        nh_job_end(*job, NH_JOB_FAILED, NH_CODE_BUSY, detail);
        return NH_CODE_BUSY;
    }
    otError e = OT_ERROR_NONE;
    otDeviceRole role = otThreadGetDeviceRole(ot());
    if (create) {
        if (otDatasetIsCommissioned(ot()) || role != OT_DEVICE_ROLE_DISABLED) {
            e = OT_ERROR_ALREADY;
        } else {
            otOperationalDataset ds;
            memset(&ds, 0, sizeof ds);
            e = otDatasetCreateNewNetwork(ot(), &ds);
            if (e == OT_ERROR_NONE) {
                ds.mChannel = (uint16_t)ch;
                ds.mComponents.mIsChannelPresent = true;
                snprintf(ds.mNetworkName.m8, sizeof ds.mNetworkName.m8, "NH-LAB-%04X", (unsigned)(esp_random() & 0xffff));
                ds.mComponents.mIsNetworkNamePresent = true;
                e = otDatasetSetActive(ot(), &ds);
            }
            memset(&ds, 0, sizeof ds); /* drop key material from the stack */
        }
    } else if (!otDatasetIsCommissioned(ot())) {
        e = OT_ERROR_INVALID_STATE;
    } else if (role >= OT_DEVICE_ROLE_CHILD) {
        e = OT_ERROR_ALREADY;
    }
    if (e == OT_ERROR_NONE) {
        nh_lock();
        t.attach_job = *job;
        nh_unlock();
        e = otIp6SetEnabled(ot(), true);
        ensure_socket_locked();
        if (e == OT_ERROR_NONE) e = otThreadSetEnabled(ot(), true);
    }
    esp_openthread_lock_release();
    if (e != OT_ERROR_NONE) {
        nh_lock();
        t.attach_job = 0;
        nh_unlock();
        snprintf(detail, dl, "%s", e == OT_ERROR_ALREADY         ? "a dataset/attachment already exists; TH LEAVE first"
                                   : e == OT_ERROR_INVALID_STATE ? "no dataset; provision with TH DATASET SET on USB"
                                                                 : otThreadErrorToString(e));
        nh_job_end(*job, NH_JOB_FAILED, NH_CODE_INVALID, detail);
        return NH_CODE_INVALID;
    }
    return NH_CODE_OK;
}

static nh_code_t th_leave(nh_out_t *out, char *detail, size_t dl)
{
    nh_code_t c = need_ready(detail, dl);
    if (c != NH_CODE_OK) return c;
    nh_lock();
    bool busy = g_nh.gov.state != NH_GOV_READY;
    nh_unlock();
    if (busy) {
        snprintf(detail, dl, "radio busy; retry when idle");
        return NH_CODE_BUSY;
    }
    if (!ot_lock(detail, dl)) return NH_CODE_BUSY;
    otThreadSetEnabled(ot(), false);
    if (s_sock_open) {
        otUdpClose(ot(), &s_sock);
        s_sock_open = false;
    }
    otIp6SetEnabled(ot(), false);
    otError e = otInstanceErasePersistentInfo(ot());
    esp_openthread_lock_release();
    char b[128];
    nh_json_t j;
    nh_json_begin(&j, b, sizeof b);
    nh_json_str(&j, "t", "th.leave");
    nh_json_str(&j, "note", e == OT_ERROR_NONE ? "detached; dataset erased" : "detached; dataset erase failed");
    nh_json_end(&j);
    nh_out_line(out, b);
    return e == OT_ERROR_NONE ? NH_CODE_OK : NH_CODE_ERROR;
}

static nh_code_t th_mutate(int argc, char **argv, uint32_t *job, nh_out_t *out, char *detail, size_t dl)
{
    if (scan_still_running(detail, dl)) return NH_CODE_BUSY;
    const char *op = argv[1];
    uint32_t ch = 0;
    if (!strcmp(op, "FORM") && argc == 3) {
        if (!nh_parse_u32(argv[2], &ch, 11, 26)) {
            snprintf(detail, dl, "channel must be 11-26");
            return NH_CODE_INVALID;
        }
        return attach("th.form", argv[2], true, ch, job, detail, dl);
    }
    if (!strcmp(op, "JOIN") && argc == 2) return attach("th.join", "stored dataset", false, 0, job, detail, dl);
    if (!strcmp(op, "LEAVE") && argc == 2) return th_leave(out, detail, dl);
    snprintf(detail, dl, "TH FORM <11-26>|JOIN|LEAVE");
    return NH_CODE_INVALID;
}

/* Local console only: dataset provisioning (secret material). */
static bool th_local(int argc, char **argv, nh_out_t *out)
{
    /* argv: TH DATASET SET <hex> | TH DATASET CLEAR */
    if (argc == 4 && !strcmp(argv[2], "SET")) {
        size_t n = strlen(argv[3]);
        otOperationalDatasetTlvs tlvs;
        memset(&tlvs, 0, sizeof tlvs);
        if (n == 0 || n % 2 || n / 2 > sizeof tlvs.mTlvs || !nh_hex_to_bytes(argv[3], tlvs.mTlvs, n / 2)) {
            nh_out_line(out, "ERR dataset must be hex TLVs (ot-cli `dataset active -x`)");
            return true;
        }
        tlvs.mLength = (uint8_t)(n / 2);
        memset(argv[3], 0, n);
        if (!ot_lock(NULL, 0)) {
            memset(&tlvs, 0, sizeof tlvs); /* holds the network key and PSKc */
            nh_out_line(out, "ERR openthread busy");
            return true;
        }
        otOperationalDataset ds;
        otError e = otDatasetParseTlvs(&tlvs, &ds);
        if (e == OT_ERROR_NONE) e = otDatasetSetActiveTlvs(ot(), &tlvs);
        if (e == OT_ERROR_NONE) {
            char xp[17];
            hex_bytes(ds.mExtendedPanId.m8, 8, xp);
            nh_out_linef(out, "DATASET STORED name=%s ch=%u pan=0x%04x xpan=%s (key not shown)", ds.mNetworkName.m8,
                         ds.mChannel, ds.mPanId, xp);
            nh_out_line(out, "Attach with TH JOIN (console) or MESH X ... TH JOIN (authenticated)");
        } else {
            nh_out_linef(out, "ERR dataset rejected: %s", otThreadErrorToString(e));
        }
        esp_openthread_lock_release();
        memset(&ds, 0, sizeof ds);
        memset(&tlvs, 0, sizeof tlvs);
        return true;
    }
    if (argc == 3 && !strcmp(argv[2], "CLEAR")) {
        char d[48];
        nh_code_t c = th_leave(out, d, sizeof d);
        if (c != NH_CODE_OK) nh_out_linef(out, "ERR %s", d);
        return true;
    }
    nh_out_line(out, "ERR TH DATASET SET <hex> | TH DATASET CLEAR");
    return true;
}

/* ---- tables ------------------------------------------------------------------- */

static void page_record(nh_out_t *out, uint32_t page, unsigned total, const char *src)
{
    char b[160];
    nh_json_t j;
    nh_json_begin(&j, b, sizeof b);
    nh_json_str(&j, "t", "page");
    nh_json_uint(&j, "page", page);
    nh_json_uint(&j, "pages", total ? (total + 7) / 8 : 1);
    nh_json_uint(&j, "total", total);
    if (src) nh_json_str(&j, "src", src);
    nh_json_end(&j);
    nh_out_line(out, b);
}

static nh_code_t th_list(int argc, char **argv, nh_out_t *out, char *detail, size_t dl)
{
    const char *what = argv[1];
    uint32_t page = 1;
    if (argc >= 3 && !nh_parse_u32(argv[2], &page, 1, 99)) {
        snprintf(detail, dl, "page must be 1-99");
        return NH_CODE_INVALID;
    }
    char b[NH_JSON_LINE_MAX], ext[17];
    nh_json_t j;
    if (!strcmp(what, "BR")) {
        nh_json_begin(&j, b, sizeof b);
        nh_json_str(&j, "t", "th.br");
        nh_json_bool(&j, "configured", false);
        nh_json_str(&j, "note", "native node is not a Border Router; NEXUS OTBR needs a dedicated RCP");
        nh_json_end(&j);
        nh_out_line(out, b);
        return NH_CODE_OK;
    }
    nh_code_t c = need_ready(detail, dl);
    if (c != NH_CODE_OK) return c;
    if (!ot_lock(detail, dl)) return NH_CODE_BUSY;
    otDeviceRole role = otThreadGetDeviceRole(ot());
    unsigned idx = 0;
    if (!strcmp(what, "NEIGHBORS")) {
        otNeighborInfoIterator it = OT_NEIGHBOR_INFO_ITERATOR_INIT;
        otNeighborInfo n;
        while (idx < 64 && otThreadGetNextNeighborInfo(ot(), &it, &n) == OT_ERROR_NONE) {
            if (idx / 8 + 1 == page) {
                hex_bytes(n.mExtAddress.m8, 8, ext);
                nh_json_begin(&j, b, sizeof b);
                nh_json_str(&j, "t", "th.nbr");
                nh_json_str(&j, "src", "neighbor_table");
                nh_json_str(&j, "ext", ext);
                nh_json_hex(&j, "rloc", n.mRloc16, 4);
                nh_json_uint(&j, "age", n.mAge);
                nh_json_int(&j, "rssi", n.mAverageRssi);
                nh_json_int(&j, "last", n.mLastRssi);
                nh_json_uint(&j, "lqi_in", n.mLinkQualityIn);
                nh_json_bool(&j, "child", n.mIsChild);
                nh_json_bool(&j, "rxon", n.mRxOnWhenIdle);
                nh_json_bool(&j, "ftd", n.mFullThreadDevice);
                nh_json_uint(&j, "ver", n.mVersion);
                nh_json_end(&j);
                nh_out_line(out, b);
            }
            ++idx;
        }
        esp_openthread_lock_release();
        page_record(out, page, idx, role >= OT_DEVICE_ROLE_CHILD ? NULL : "not attached");
        return NH_CODE_OK;
    }
    if (!strcmp(what, "ROUTERS")) {
        if (role == OT_DEVICE_ROLE_CHILD) {
            otRouterInfo p;
            if (otThreadGetParentInfo(ot(), &p) == OT_ERROR_NONE && page == 1) {
                hex_bytes(p.mExtAddress.m8, 8, ext);
                nh_json_begin(&j, b, sizeof b);
                nh_json_str(&j, "t", "th.router");
                nh_json_str(&j, "src", "parent");
                nh_json_uint(&j, "id", p.mRouterId);
                nh_json_hex(&j, "rloc", p.mRloc16, 4);
                nh_json_str(&j, "ext", ext);
                nh_json_uint(&j, "lqi_in", p.mLinkQualityIn);
                nh_json_uint(&j, "lqi_out", p.mLinkQualityOut);
                nh_json_uint(&j, "age", p.mAge);
                nh_json_end(&j);
                nh_out_line(out, b);
                idx = 1;
            }
            esp_openthread_lock_release();
            page_record(out, page, idx, "child: parent only (router table not held by children)");
            return NH_CODE_OK;
        }
        uint8_t max = otThreadGetMaxRouterId(ot());
        for (uint16_t id = 0; id <= max; ++id) {
            otRouterInfo r;
            if (otThreadGetRouterInfo(ot(), id, &r) != OT_ERROR_NONE || !r.mAllocated) continue;
            if (idx / 8 + 1 == page) {
                hex_bytes(r.mExtAddress.m8, 8, ext);
                nh_json_begin(&j, b, sizeof b);
                nh_json_str(&j, "t", "th.router");
                nh_json_str(&j, "src", "router_table");
                nh_json_uint(&j, "id", r.mRouterId);
                nh_json_hex(&j, "rloc", r.mRloc16, 4);
                nh_json_str(&j, "ext", ext);
                nh_json_uint(&j, "next", r.mNextHop);
                nh_json_uint(&j, "cost", r.mPathCost);
                nh_json_uint(&j, "lqi_in", r.mLinkQualityIn);
                nh_json_uint(&j, "lqi_out", r.mLinkQualityOut);
                nh_json_uint(&j, "age", r.mAge);
                nh_json_bool(&j, "link", r.mLinkEstablished);
                nh_json_end(&j);
                nh_out_line(out, b);
            }
            ++idx;
        }
        esp_openthread_lock_release();
        page_record(out, page, idx, role >= OT_DEVICE_ROLE_ROUTER ? NULL : "not a router");
        return NH_CODE_OK;
    }
    if (!strcmp(what, "ADDRS")) {
        for (const otNetifAddress *a = otIp6GetUnicastAddresses(ot()); a && idx < 32; a = a->mNext, ++idx) {
            char s[OT_IP6_ADDRESS_STRING_SIZE];
            otIp6AddressToString(&a->mAddress, s, sizeof s);
            const char *scope = a->mRloc ? "rloc" : a->mMeshLocal ? "ml-eid" : (a->mAddress.mFields.m8[0] == 0xfe &&
                                                                               (a->mAddress.mFields.m8[1] & 0xc0) == 0x80)
                                                                                  ? "link-local"
                                                                                  : "other";
            static const char *origins[] = {"thread", "slaac", "dhcp6", "manual"};
            nh_json_begin(&j, b, sizeof b);
            nh_json_str(&j, "t", "th.addr");
            nh_json_str(&j, "addr", s);
            nh_json_uint(&j, "plen", a->mPrefixLength);
            nh_json_str(&j, "scope", scope);
            nh_json_str(&j, "origin", origins[a->mAddressOrigin & 3]);
            nh_json_bool(&j, "pref", a->mPreferred);
            nh_json_end(&j);
            nh_out_line(out, b);
        }
        esp_openthread_lock_release();
        page_record(out, 1, idx, NULL);
        return NH_CODE_OK;
    }
    esp_openthread_lock_release();
    snprintf(detail, dl, "MESH TH NEIGHBORS|ROUTERS|ADDRS|BR [page]");
    return NH_CODE_INVALID;
}

static void th_abort(uint32_t job)
{
    nh_lock();
    bool ping = t.ping_job == job;
    if (ping) t.ping_job = 0;
    if (t.svc_job == job) t.svc_job = 0;
    if (t.scan_job == job) t.scan_job = 0;
    nh_unlock();
    if (ping && esp_openthread_lock_acquire(LOCK_TICKS)) {
        otPingSenderStop(ot());
        esp_openthread_lock_release();
    }
}

static const nh_engine_t s_engine = {
    .proto = "th",
    .features = "th.status th.scan th.energy th.form th.join th.leave th.role th.addrs th.neighbors th.routers "
                "th.ping th.service th.br",
    .state = state_record,
    .legacy_status = legacy_status,
    .start = th_start,
    .mutate = th_mutate,
    .list = th_list,
    .abort = th_abort,
    .legacy_scan = NULL,
    .local = th_local,
};

const nh_engine_t *nh_engine = &s_engine;

void nh_engine_init(void)
{
    static esp_openthread_config_t cfg = {
        .platform_config =
            {
                .radio_config = {.radio_mode = RADIO_MODE_NATIVE},
                .host_config = {.host_connection_mode = HOST_CONNECTION_MODE_NONE},
                .port_config = {.storage_partition_name = "otstore", .netif_queue_size = 10, .task_queue_size = 10},
            },
    };
    const esp_timer_create_args_t ta = {.callback = svc_timeout_cb, .name = "th_svc"};
    esp_timer_create(&ta, &s_svc_timer);
    if (!nh_settings_storage_ready("otstore")) {
        /* OpenThread would assert on an uninitialized settings partition. */
        nh_lock();
        t.fault = true;
        snprintf(t.note, sizeof t.note, "otstore unreadable; stack not started");
        nh_gov_fault(&g_nh.gov, "otstore unreadable", nh_now_ms());
        nh_unlock();
        ESP_LOGE(TAG, "otstore not initialized; OpenThread not started");
        return;
    }
    snprintf(t.note, sizeof t.note, "starting");
    esp_vfs_eventfd_config_t ev = {.max_fds = 3};
    esp_err_t err = esp_vfs_eventfd_register(&ev);
    if (err == ESP_OK) err = esp_openthread_start(&cfg);
    if (err != ESP_OK) {
        nh_lock();
        t.fault = true;
        snprintf(t.note, sizeof t.note, "openthread start failed: %s", esp_err_to_name(err));
        nh_gov_fault(&g_nh.gov, "openthread start failed", nh_now_ms());
        nh_unlock();
        return;
    }
    esp_openthread_lock_acquire(portMAX_DELAY);
    otSetStateChangedCallback(ot(), state_changed, NULL);
    bool resume = otDatasetIsCommissioned(ot());
    if (resume) {
        /* membership that already exists in otstore is resumed; nothing new is formed */
        otIp6SetEnabled(ot(), true);
        ensure_socket_locked();
        otThreadSetEnabled(ot(), true);
    }
    otDeviceRole role = otThreadGetDeviceRole(ot());
    esp_openthread_lock_release();
    nh_lock();
    t.ready = true;
    t.role = (uint8_t)role;
    snprintf(t.note, sizeof t.note, resume ? "stored dataset found; reattaching" : "no dataset (TH FORM or TH DATASET SET)");
    nh_gov_ready(&g_nh.gov, nh_now_ms());
    nh_unlock();
    ESP_LOGI(TAG, "openthread ready (%s)", resume ? "resuming" : "idle");
}
