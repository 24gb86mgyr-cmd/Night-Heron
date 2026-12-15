/*
 * Night Heron SENTINEL mesh firmware - command dispatcher.
 *
 * Legacy WEXP verbs (PING, VERSION, INFO, STATUS, ...) keep their original
 * text semantics. The MESH grammar adds the typed, versioned contract:
 *
 *   MESH CAPS | MESH STATUS
 *   MESH START <ZB|TH> <op> [args]          read-only radio job -> job token
 *   MESH POLL <token> | MESH PAGE <token> <n> | MESH CANCEL <token>
 *   MESH <ZB|TH> <table> [page]             snapshot tables
 *   MESH X <ctr> <mac16> <ZB|TH> <op> ...   authenticated mutation (TCP)
 *   MESH DO <ZB|TH> <op> ...                mutation, USB console only
 *
 * Every MESH reply starts with one header record:
 *   {"v":1,"t":"hdr","op":...,"ok":...,"code":...,"boot":...,"seq":...,...}
 * followed by zero or more flat JSON records. Transport success (a complete
 * frame) is independent of `ok`.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_chip_info.h"
#include "esp_heap_caps.h"
#include "esp_idf_version.h"
#include "esp_system.h"
#include "esp_wifi.h"
#include "nh_app.h"
#include "nh_jobs_api.h"
#include "nh_json.h"
#include "nh_proto.h"

#define REC_MAX 6144

static const char *MUTATIONS[] = {"ZB FORM", "ZB PERMIT", "ZB CLOSE", "ZB LEAVE", "ZB ON", "ZB OFF", "ZB TOGGLE",
                                  "ZB REPORT", "ZB REMOVE", "TH FORM", "TH JOIN", "TH LEAVE"};

static bool is_mutation(int argc, char **argv)
{
    if (argc < 2) return false;
    char v[16];
    snprintf(v, sizeof v, "%s %s", argv[0], argv[1]);
    for (size_t i = 0; i < sizeof MUTATIONS / sizeof MUTATIONS[0]; ++i) {
        if (!strcmp(v, MUTATIONS[i])) return true;
    }
    return false;
}

static void append_lines(nh_out_t *out, const char *text)
{
    char line[NH_LINE_LIMIT + 1];
    const char *p = text;
    while (*p) {
        const char *e = strchr(p, '\n');
        size_t n = e ? (size_t)(e - p) : strlen(p);
        if (n > NH_LINE_LIMIT) n = NH_LINE_LIMIT;
        memcpy(line, p, n);
        line[n] = 0;
        if (!nh_out_line(out, line)) return;
        if (!e) break;
        p = e + 1;
    }
}

static void header(nh_out_t *out, const char *op, nh_code_t code, const char *detail)
{
    char b[NH_JSON_LINE_MAX], boot[12];
    nh_json_t j;
    nh_lock();
    uint32_t seq = ++g_nh.seq;
    uint32_t bt = g_nh.boot;
    nh_unlock();
    snprintf(boot, sizeof boot, "%08lx", (unsigned long)bt);
    nh_json_begin(&j, b, sizeof b);
    nh_json_int(&j, "v", 1);
    nh_json_str(&j, "t", "hdr");
    nh_json_str(&j, "op", op);
    nh_json_bool(&j, "ok", code == NH_CODE_OK);
    nh_json_str(&j, "code", nh_code_name(code));
    if (detail && *detail) nh_json_str(&j, "detail", detail);
    nh_json_str(&j, "boot", boot);
    nh_json_uint(&j, "seq", seq);
    nh_json_uint(&j, "up", nh_now_ms());
    nh_json_str(&j, "fw", NH_FW_ID);
    nh_json_str(&j, "profile", NH_PROFILE_NAME);
    nh_json_end(&j);
    nh_out_line(out, b);
}

static void reply(nh_out_t *out, const char *op, nh_code_t code, const char *detail, const nh_out_t *recs)
{
    header(out, op, code, detail);
    if (recs && recs->len) append_lines(out, recs->buf);
    if (recs && recs->truncated) nh_out_line(out, "{\"t\":\"err\",\"code\":\"PARTIAL\",\"detail\":\"records truncated\"}");
}

/* caller holds the app lock */
static void job_record(nh_out_t *o, const nh_job_t *j)
{
    char b[NH_JSON_LINE_MAX], tok[24];
    nh_json_t js;
    nh_job_token(g_nh.boot, j->id, tok);
    nh_json_begin(&js, b, sizeof b);
    nh_json_str(&js, "t", "job");
    nh_json_str(&js, "job", tok);
    nh_json_str(&js, "op", j->op);
    if (j->args[0]) nh_json_str(&js, "args", j->args);
    nh_json_str(&js, "state", nh_job_state_name(j->state));
    nh_json_str(&js, "code", nh_code_name(j->code));
    if (j->detail[0]) nh_json_str(&js, "detail", j->detail);
    nh_json_uint(&js, "records", j->nrec);
    nh_json_uint(&js, "pages", nh_job_pages(j));
    nh_json_uint(&js, "age", nh_now_ms() - j->created);
    nh_json_bool(&js, "mut", j->mutation);
    if (nh_json_end(&js)) nh_out_line(o, b);
}

static void caps(nh_out_t *recs)
{
    char b[NH_JSON_LINE_MAX], boot[12];
    nh_json_t j;
    nh_lock();
    bool key = g_nh.auth.have_key;
    uint32_t ctr = g_nh.auth.last_ctr;
    uint32_t now = nh_now_ms();
    uint32_t fails = g_nh.auth.fails;
    uint32_t locked_ms = g_nh.auth.locked && (int32_t)(g_nh.auth.lock_until - now) > 0 ? g_nh.auth.lock_until - now : 0;
    snprintf(boot, sizeof boot, "%08lx", (unsigned long)g_nh.boot);
    nh_unlock();
    nh_json_begin(&j, b, sizeof b);
    nh_json_str(&j, "t", "caps");
    nh_json_int(&j, "schema", 1);
    nh_json_str(&j, "profile", NH_PROFILE_NAME);
    nh_json_str(&j, "fw", NH_FW_ID);
    nh_json_str(&j, "boot", boot);
    nh_json_str(&j, "proto", nh_engine && nh_engine->proto ? nh_engine->proto : "none");
    nh_json_str(&j, "features", nh_engine && nh_engine->features ? nh_engine->features : "");
    nh_json_str(&j, "auth", "hmac-sha256-64");
    nh_json_bool(&j, "key", key);
    nh_json_uint(&j, "ctr", ctr);
    nh_json_uint(&j, "auth_fails", fails);       /* failed MACs since the last success */
    nh_json_uint(&j, "auth_locked_ms", locked_ms); /* >0: signed requests refused (5 bad MACs) */
    nh_json_str(&j, "limits", "cmd=115 line=512 frame=65536 page=8 jobs=6");
    nh_json_end(&j);
    nh_out_line(recs, b);
}

static void status(nh_out_t *recs)
{
    char b[NH_JSON_LINE_MAX];
    nh_json_t j;
    const uint32_t ic = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
    nh_lock();
    nh_gov_t g = g_nh.gov;
    nh_job_t *run = nh_jobs_running(&g_nh.jobs);
    char tok[24] = "";
    if (run) nh_job_token(g_nh.boot, run->id, tok);
    nh_unlock();
    nh_json_begin(&j, b, sizeof b);
    nh_json_str(&j, "t", "status");
    nh_json_str(&j, "gov", nh_gov_state_name(g.state));
    nh_json_str(&j, "owner", nh_owner_name(g.owner));
    if (tok[0]) nh_json_str(&j, "job", tok);
    if (g.fault[0]) nh_json_str(&j, "fault", g.fault);
    nh_json_uint(&j, "admits", g.admits);
    nh_json_uint(&j, "denials", g.denials);
    nh_json_uint(&j, "heap", heap_caps_get_free_size(ic));
    nh_json_uint(&j, "heap_min", heap_caps_get_minimum_free_size(ic));
    nh_json_uint(&j, "heap_blk", heap_caps_get_largest_free_block(ic));
    nh_json_uint(&j, "psram", heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
    nh_json_int(&j, "reset", (int)esp_reset_reason());
    nh_json_end(&j);
    nh_out_line(recs, b);
    nh_wifi_status_record(recs);
    if (nh_engine && nh_engine->state) nh_engine->state(recs);
}

/* Resolves a job token under the lock; writes an error reply if invalid. */
static nh_job_t *token_job(const char *tok, const char *op, nh_out_t *out)
{
    uint32_t id = 0;
    int r = nh_job_token_parse(tok, g_nh.boot, &id);
    if (r < 0) {
        nh_unlock();
        reply(out, op, NH_CODE_INVALID, "job token must be <boot>-<id>", NULL);
        return NULL;
    }
    if (r == 0) {
        nh_unlock();
        reply(out, op, NH_CODE_INVALID, "stale job token from a previous boot", NULL);
        return NULL;
    }
    nh_job_t *j = nh_jobs_find(&g_nh.jobs, id);
    if (!j) {
        nh_unlock();
        reply(out, op, NH_CODE_INVALID, "unknown or expired job", NULL);
        return NULL;
    }
    return j;
}

static bool proto_ok(const char *p, nh_out_t *out, const char *op)
{
    const char *have = nh_engine && nh_engine->proto ? nh_engine->proto : NULL;
    char want[4];
    snprintf(want, sizeof want, "%s", p);
    for (char *c = want; *c; ++c) *c = (char)(*c | 0x20);
    if (strcmp(want, "zb") && strcmp(want, "th")) {
        reply(out, op, NH_CODE_INVALID, "protocol must be ZB or TH", NULL);
        return false;
    }
    if (!have || strcmp(have, want)) {
        char d[64];
        snprintf(d, sizeof d, "profile %s does not execute %s", NH_PROFILE_NAME,
                 !strcmp(want, "zb") ? "Zigbee" : "Thread");
        reply(out, op, NH_CODE_UNSUPPORTED, d, NULL);
        return false;
    }
    return true;
}

static void job_started(nh_out_t *out, const char *op, uint32_t id)
{
    nh_out_t recs;
    char rb[NH_JSON_LINE_MAX + 2];
    nh_out_init(&recs, rb, sizeof rb);
    nh_lock();
    nh_job_t *j = nh_jobs_find(&g_nh.jobs, id);
    if (j) job_record(&recs, j);
    nh_unlock();
    reply(out, op, NH_CODE_OK, NULL, &recs);
}

static void do_mutation(int argc, char **argv, nh_out_t *out, const char *op)
{
    if (!proto_ok(argv[0], out, op)) return;
    if (!nh_engine->mutate) {
        reply(out, op, NH_CODE_UNSUPPORTED, "no mutations in this profile", NULL);
        return;
    }
    char *rb = malloc(REC_MAX);
    if (!rb) {
        reply(out, op, NH_CODE_ERROR, "no memory", NULL);
        return;
    }
    nh_out_t recs;
    nh_out_init(&recs, rb, REC_MAX);
    char detail[64] = "";
    uint32_t job = 0;
    nh_code_t c = nh_engine->mutate(argc, argv, &job, &recs, detail, sizeof detail);
    if (c == NH_CODE_OK && job) {
        nh_lock();
        nh_job_t *j = nh_jobs_find(&g_nh.jobs, job);
        if (j) job_record(&recs, j);
        nh_unlock();
    }
    reply(out, op, c, detail, &recs);
    free(rb);
}

static void mesh(char *canon, int argc, char **argv, nh_out_t *out, const nh_ctx_t *ctx)
{
    /* argv[0] == "MESH" */
    if (argc < 2) {
        reply(out, "help", NH_CODE_INVALID, "MESH CAPS|STATUS|START|POLL|PAGE|CANCEL|ZB|TH|X", NULL);
        return;
    }
    const char *v = argv[1];
    char *rb = NULL;
    nh_out_t recs;
    if (!strcmp(v, "CAPS") && argc == 2) {
        char b[NH_JSON_LINE_MAX + 2];
        nh_out_init(&recs, b, sizeof b);
        caps(&recs);
        reply(out, "caps", NH_CODE_OK, NULL, &recs);
        return;
    }
    if (!strcmp(v, "STATUS") && argc == 2) {
        rb = malloc(REC_MAX);
        if (!rb) {
            reply(out, "status", NH_CODE_ERROR, "no memory", NULL);
            return;
        }
        nh_out_init(&recs, rb, REC_MAX);
        status(&recs);
        reply(out, "status", NH_CODE_OK, NULL, &recs);
        free(rb);
        return;
    }
    if (!strcmp(v, "START") && argc >= 4) {
        if (!proto_ok(argv[2], out, "start")) return;
        if (is_mutation(argc - 2, argv + 2)) {
            reply(out, "start", NH_CODE_DENIED, "mutations require MESH X (authenticated) or the USB console", NULL);
            return;
        }
        char detail[64] = "";
        uint32_t id = 0;
        nh_code_t c = nh_engine->start ? nh_engine->start(argc - 2, argv + 2, &id, detail, sizeof detail)
                                       : NH_CODE_UNSUPPORTED;
        if (c == NH_CODE_OK && id) {
            job_started(out, "start", id);
        } else {
            reply(out, "start", c == NH_CODE_OK ? NH_CODE_ERROR : c, detail, NULL);
        }
        return;
    }
    if ((!strcmp(v, "POLL") && argc == 3) || (!strcmp(v, "PAGE") && argc == 4) || (!strcmp(v, "CANCEL") && argc == 3)) {
        const char *op = !strcmp(v, "POLL") ? "poll" : !strcmp(v, "PAGE") ? "page" : "cancel";
        uint32_t page = 0;
        if (argc == 4 && !nh_parse_u32(argv[3], &page, 1, 999)) {
            reply(out, op, NH_CODE_INVALID, "page must be 1-999", NULL);
            return;
        }
        rb = malloc(REC_MAX);
        if (!rb) {
            reply(out, op, NH_CODE_ERROR, "no memory", NULL);
            return;
        }
        nh_out_init(&recs, rb, REC_MAX);
        nh_lock();
        nh_job_t *j = token_job(argv[2], op, out);
        if (!j) {
            free(rb);
            return;
        }
        uint32_t id = j->id;
        bool abort_engine = false;
        nh_code_t code = NH_CODE_OK;
        const char *detail = NULL;
        if (!strcmp(op, "cancel")) {
            if (j->state == NH_JOB_RUNNING) {
                if (j->mutation) {
                    code = NH_CODE_DENIED;
                    detail = "a running network change cannot be cancelled";
                } else {
                    j->cancel = true;
                    nh_gov_stopping(&g_nh.gov, id, nh_now_ms());
                    abort_engine = true;
                }
            }
        }
        if (!strcmp(op, "page")) {
            uint16_t first = 0, count = 0;
            if (!nh_job_page_range(j, (uint16_t)page, &first, &count)) {
                code = NH_CODE_INVALID;
                detail = "no such page";
            } else {
                job_record(&recs, j);
                for (uint16_t i = 0; i < count; ++i) nh_out_line(&recs, nh_job_rec(j, (uint16_t)(first + i)));
            }
        } else {
            job_record(&recs, j);
        }
        nh_unlock();
        if (abort_engine) {
            if (nh_engine && nh_engine->abort) nh_engine->abort(id);
            nh_job_end(id, NH_JOB_CANCELLED, NH_CODE_OK, "cancelled by request");
            nh_out_reset(&recs);
            nh_lock();
            nh_job_t *k = nh_jobs_find(&g_nh.jobs, id);
            if (k) job_record(&recs, k);
            nh_unlock();
        }
        reply(out, op, code, detail, &recs);
        free(rb);
        return;
    }
    if ((!strcmp(v, "ZB") || !strcmp(v, "TH")) && argc >= 3) {
        if (!proto_ok(v, out, "list")) return;
        rb = malloc(REC_MAX);
        if (!rb) {
            reply(out, "list", NH_CODE_ERROR, "no memory", NULL);
            return;
        }
        nh_out_init(&recs, rb, REC_MAX);
        char detail[64] = "";
        nh_code_t c = nh_engine->list ? nh_engine->list(argc - 1, argv + 1, &recs, detail, sizeof detail)
                                      : NH_CODE_UNSUPPORTED;
        reply(out, "list", c, detail, &recs);
        free(rb);
        return;
    }
    if (!strcmp(v, "X")) {
        if (argc < 6) {
            reply(out, "x", NH_CODE_INVALID, "MESH X <counter> <mac16> <ZB|TH> <op> [args]", NULL);
            return;
        }
        /* canonical operation text = everything after the MAC token */
        const char *op = canon;
        for (int sp = 0; sp < 4 && op; ++sp) {
            op = strchr(op, ' ');
            if (op) ++op;
        }
        if (!op || !*op) {
            reply(out, "x", NH_CODE_INVALID, "missing operation", NULL);
            return;
        }
        char opcopy[NH_CMD_MAX + 1];
        snprintf(opcopy, sizeof opcopy, "%s", op);
        if (!is_mutation(argc - 4, argv + 4)) {
            reply(out, "x", NH_CODE_INVALID, "MESH X carries mutations only; use MESH START for reads", NULL);
            return;
        }
        nh_lock();
        nh_auth_result_t ar = nh_auth_check(&g_nh.auth, argv[2], argv[3], opcopy, nh_now_ms());
        nh_unlock();
        if (ar != NH_AUTH_OK) {
            char d[48];
            snprintf(d, sizeof d, "authentication: %s", nh_auth_result_name(ar));
            reply(out, "x", ar == NH_AUTH_BAD_FORMAT ? NH_CODE_INVALID : NH_CODE_DENIED, d, NULL);
            return;
        }
        do_mutation(argc - 4, argv + 4, out, "x");
        return;
    }
    if (!strcmp(v, "DO") && argc >= 4) {
        if (!ctx->local) {
            reply(out, "do", NH_CODE_DENIED, "MESH DO is accepted on the USB console only", NULL);
            return;
        }
        if (!is_mutation(argc - 2, argv + 2)) {
            reply(out, "do", NH_CODE_INVALID, "not a mutation verb", NULL);
            return;
        }
        do_mutation(argc - 2, argv + 2, out, "do");
        return;
    }
    reply(out, "help", NH_CODE_INVALID, "unknown MESH command", NULL);
}

static const char COMMANDS[] =
    "C5 COMMANDS (" NH_FW_ID ")\n"
    "PING VERSION INFO STATUS UPTIME MEMORY NETINFO CHANNEL CAPS TIME\n"
    "BRIDGE STATUS COMMANDS WIFI HELP"
#if CONFIG_NH_PROFILE_WEXP
    " WIFI SCAN24 WIFI SCAN5"
#endif
    "\nZB STATUS ZB SCAN (legacy text)\n"
    "MESH CAPS | MESH STATUS\n"
    "MESH START ZB SCAN|ENERGY|INTERVIEW <short>|READ <short> <ep> <cluster> <attr[,attr]>|NBR <short>\n"
    "MESH START TH SCAN|ENERGY|PING <ipv6> [count]|SERVICE <ipv6>\n"
    "MESH POLL <job> | MESH PAGE <job> <n> | MESH CANCEL <job>\n"
    "MESH ZB DEVICES|DEVICE <short>|NEIGHBORS|REPORTS [page] | MESH TH NEIGHBORS|ROUTERS|ADDRS|BR\n"
    "MESH X <ctr> <mac16> <mutation>   (authenticated; see PROTOCOL-MESH.md)";

static void legacy(const char *cmd, int argc, char **argv, nh_out_t *out, const nh_ctx_t *ctx)
{
    const uint32_t ic = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
    if (!strcmp(cmd, "PING")) {
        nh_out_line(out, "PONG FROM ESP32-C5");
    } else if (!strcmp(cmd, "VERSION")) {
        nh_out_line(out, "ESP32-C5 BRIDGE VERSION: " NH_FW_ID);
    } else if (!strcmp(cmd, "INFO")) {
        esp_chip_info_t ci;
        esp_chip_info(&ci);
        nh_out_linef(out, "FIRMWARE=%s PROFILE=%s", NH_FW_ID, NH_PROFILE_NAME);
        nh_out_linef(out, "CHIP=ESP32-C5 REV=%u.%u CORES=%u IDF=%s", ci.revision / 100, ci.revision % 100, ci.cores,
                     esp_get_idf_version());
        nh_out_line(out, "BUILD=reproducible (see release/<profile>/manifest.json for hashes)");
        nh_out_line(out, "TRANSPORT=TCP 2323 one-shot framed; mutations via MESH X only");
    } else if (!strcmp(cmd, "STATUS") || !strcmp(cmd, "BRIDGE STATUS")) {
        nh_lock();
        nh_gov_t g = g_nh.gov;
        uint32_t tr = g_nh.tcp_requests, rj = g_nh.tcp_rejects, cr = g_nh.console_requests;
        nh_unlock();
        nh_out_line(out, "BRIDGE: ONLINE");
        nh_out_linef(out, "PROFILE=%s GOVERNOR=%s OWNER=%s", NH_PROFILE_NAME, nh_gov_state_name(g.state),
                     nh_owner_name(g.owner));
        nh_out_linef(out, "UPTIME_S=%lu HEAP=%lu", (unsigned long)(nh_now_ms() / 1000),
                     (unsigned long)heap_caps_get_free_size(ic));
        nh_out_linef(out, "TCP_REQUESTS=%lu TCP_REJECTS=%lu CONSOLE=%lu", (unsigned long)tr, (unsigned long)rj,
                     (unsigned long)cr);
        nh_wifi_status_text(out);
    } else if (!strcmp(cmd, "UPTIME")) {
        nh_out_linef(out, "UPTIME_S=%lu", (unsigned long)(nh_now_ms() / 1000));
    } else if (!strcmp(cmd, "MEMORY")) {
        nh_out_linef(out, "INTERNAL_FREE=%lu MIN=%lu LARGEST=%lu", (unsigned long)heap_caps_get_free_size(ic),
                     (unsigned long)heap_caps_get_minimum_free_size(ic),
                     (unsigned long)heap_caps_get_largest_free_block(ic));
        size_t ps = heap_caps_get_total_size(MALLOC_CAP_SPIRAM);
        if (ps) {
            nh_out_linef(out, "PSRAM_FREE=%lu PSRAM_TOTAL=%lu", (unsigned long)heap_caps_get_free_size(MALLOC_CAP_SPIRAM),
                         (unsigned long)ps);
        } else {
            nh_out_line(out, "PSRAM=NOT DETECTED");
        }
    } else if (!strcmp(cmd, "NETINFO")) {
        nh_wifi_status_text(out);
    } else if (!strcmp(cmd, "CHANNEL")) {
        wifi_ap_record_t ap;
        if (nh_wifi_connected() && esp_wifi_sta_get_ap_info(&ap) == ESP_OK) {
            nh_out_linef(out, "WIFI_CHANNEL=%u BAND=%s", ap.primary, ap.primary > 14 ? "5GHz" : "2.4GHz");
        } else {
            nh_out_line(out, "WIFI_CHANNEL=NONE");
        }
    } else if (!strcmp(cmd, "CAPS")) {
        nh_out_linef(out, "PROFILE=%s", NH_PROFILE_NAME);
        nh_out_linef(out, "MESH=%s", nh_engine && nh_engine->proto ? nh_engine->proto : "none");
        nh_out_linef(out, "FEATURES=%s", nh_engine && nh_engine->features ? nh_engine->features : "");
        nh_out_line(out, "SCHEMA=NH-MESH-1 (MESH CAPS for typed capabilities)");
    } else if (!strcmp(cmd, "TIME")) {
        nh_out_linef(out, "UPTIME_MS=%lu", (unsigned long)nh_now_ms());
        nh_out_line(out, "WALL_CLOCK=NOT SET (no SNTP; hosts record receipt time)");
    } else if (!strcmp(cmd, "COMMANDS") || !strcmp(cmd, "LS") || !strcmp(cmd, "HELP")) {
        nh_out_line(out, COMMANDS);
    } else if (!strcmp(cmd, "WIFI HELP")) {
        nh_out_line(out, "WIFI SCAN24 / WIFI SCAN5 (wexp profile only; mesh profiles keep the RF path for 802.15.4)");
        nh_out_line(out, "Station credentials are provisioned on the USB console: WIFI SET \"ssid\" \"pass\"");
    } else if (!strcmp(cmd, "WIFI SCAN24") || !strcmp(cmd, "WIFI SCAN5")) {
#if CONFIG_NH_PROFILE_WEXP
        uint32_t id = 0;
        nh_code_t c = nh_job_begin("wifi.scan", cmd + 10, NH_OWNER_WIFI_DIAG, 30000, false, &id);
        if (c != NH_CODE_OK) {
            nh_out_linef(out, "ERR %s: radio governor", nh_code_name(c));
            return;
        }
        c = nh_wifi_scan_text(!strcmp(cmd, "WIFI SCAN5"), out);
        nh_job_end(id, c == NH_CODE_OK ? NH_JOB_DONE : NH_JOB_FAILED, c, NULL);
#else
        nh_out_line(out, "ERR UNSUPPORTED: Wi-Fi scanning is denied in the " NH_PROFILE_NAME
                         " profile (shared RF path with 802.15.4)");
#endif
    } else if (!strcmp(cmd, "ZB STATUS")) {
        if (nh_engine && nh_engine->legacy_status) {
            nh_engine->legacy_status(out);
        } else {
            nh_out_line(out, "ZB_STATE=UNSUPPORTED");
            nh_out_line(out, "ZB_ROLE=NONE");
            nh_out_line(out, "ZB_NOTE=profile " NH_PROFILE_NAME " has no Zigbee stack");
        }
    } else if (!strcmp(cmd, "ZB SCAN")) {
        if (nh_engine && nh_engine->legacy_scan) {
            nh_engine->legacy_scan(out);
        } else {
            nh_out_line(out, "ERR UNSUPPORTED: profile " NH_PROFILE_NAME " has no Zigbee stack");
        }
    } else if (!strncmp(cmd, "4CAST", 5) || !strncmp(cmd, "4C ", 3)) {
        nh_out_line(out, "ERR UNSUPPORTED: weather is not part of the v8 mesh images (v7.1.1 feature)");
    } else if (argc >= 2 && is_mutation(argc, argv)) {
        if (!ctx->local) {
            nh_out_line(out, "ERR DENIED: mutations require MESH X (authenticated) or the USB console");
            return;
        }
        do_mutation(argc, argv, out, "do");
    } else {
        nh_out_linef(out, "ERR unknown command: %.40s (COMMANDS for the list)", cmd);
    }
}

void nh_dispatch(const char *raw, nh_out_t *out, const nh_ctx_t *ctx)
{
    char canon[NH_CMD_MAX + 1], work[NH_CMD_MAX + 1];
    if (strlen(raw) > NH_CMD_MAX) {
        nh_out_line(out, "ERR command longer than 115 characters");
        return;
    }
    snprintf(canon, sizeof canon, "%s", raw);
    nh_canonical(canon);
    memcpy(work, canon, sizeof work);
    char *argv[NH_ARGV_MAX];
    int argc = nh_split(work, argv, NH_ARGV_MAX);
    if (argc == 0) {
        nh_out_line(out, "ERR empty command");
        return;
    }
    if (!strcmp(argv[0], "MESH")) {
        mesh(canon, argc, argv, out, ctx);
    } else {
        legacy(canon, argc, argv, out, ctx);
    }
}
