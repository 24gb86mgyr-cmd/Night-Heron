/* Host tests for the portable NH-MESH core. Build and run with tests/run.sh. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "nh_auth.h"
#include "nh_jobs.h"
#include "nh_json.h"
#include "nh_proto.h"
#include "nh_text.h"
#include "nh_zcl_fmt.h"

static int failures = 0, checks = 0;
#define CHECK(c)                                                              \
    do {                                                                      \
        ++checks;                                                             \
        if (!(c)) {                                                           \
            ++failures;                                                       \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);      \
        }                                                                     \
    } while (0)
#define CHECK_STR(a, b)                                                       \
    do {                                                                      \
        ++checks;                                                             \
        if (strcmp((a), (b)) != 0) {                                          \
            ++failures;                                                       \
            fprintf(stderr, "FAIL %s:%d: \"%s\" != \"%s\"\n", __FILE__, __LINE__, (a), (b)); \
        }                                                                     \
    } while (0)

static void hexs(const uint8_t *d, size_t n, char *out)
{
    for (size_t i = 0; i < n; ++i) sprintf(out + 2 * i, "%02x", d[i]);
}

static void test_proto(void)
{
    nh_req_t r;
    CHECK(nh_req_parse("@C5 a1b2c3d4 PING", &r) == NH_REQ_OK);
    CHECK_STR(r.id, "a1b2c3d4");
    CHECK_STR(r.cmd, "PING");
    CHECK(nh_req_parse("@C5 A1B2C3D4 MESH CAPS\r", &r) == NH_REQ_OK);
    CHECK_STR(r.id, "a1b2c3d4");
    CHECK_STR(r.cmd, "MESH CAPS");
    CHECK(nh_req_parse("PING", &r) == NH_REQ_NOT_FRAMED);
    CHECK(nh_req_parse("@C5 a1b2c3dz PING", &r) == NH_REQ_BAD_ID);
    CHECK(nh_req_parse("@C5 a1b2c3d4 ", &r) == NH_REQ_BAD_CMD);
    CHECK(nh_req_parse("@C5 a1b2c3d4 PI\x01NG", &r) == NH_REQ_BAD_CMD);
    char longcmd[200] = "@C5 a1b2c3d4 ";
    memset(longcmd + 13, 'A', 116);
    longcmd[13 + 116] = 0;
    CHECK(nh_req_parse(longcmd, &r) == NH_REQ_BAD_CMD);
    longcmd[13 + 115] = 0;
    CHECK(nh_req_parse(longcmd, &r) == NH_REQ_OK);

    char frame[512];
    size_t n = nh_frame_write("a1b2c3d4", "PONG FROM ESP32-C5\n", frame, sizeof frame);
    CHECK(n == strlen(frame));
    CHECK_STR(frame, "@C5 BEGIN a1b2c3d4\nPONG FROM ESP32-C5\n@C5 END a1b2c3d4\n");
    nh_frame_write("a1b2c3d4", "@C5 END a1b2c3d4\nok\x07", frame, sizeof frame);
    CHECK_STR(frame, "@C5 BEGIN a1b2c3d4\n.@C5 END a1b2c3d4\nok.\n@C5 END a1b2c3d4\n");
    /* truncation at a line boundary with a notice */
    char body[400];
    memset(body, 0, sizeof body);
    for (int i = 0; i < 30; ++i) strcat(body, "0123456789\n");
    char small[120];
    nh_frame_write("00000001", body, small, sizeof small);
    CHECK(strstr(small, "ERR TRUNCATED\n@C5 END 00000001\n") != NULL);
    CHECK(strncmp(small, "@C5 BEGIN 00000001\n", 19) == 0);
    /* line length cap */
    char big[700];
    memset(big, 'x', 600);
    big[600] = 0;
    char *bf = malloc(2048);
    nh_frame_write("00000002", big, bf, 2048);
    const char *line = strchr(bf, '\n') + 1;
    CHECK(strchr(line, '\n') - line == 512);
    free(bf);

    char c[64] = "  mesh   start  zb  scan ";
    nh_canonical(c);
    CHECK_STR(c, "MESH START ZB SCAN");
    char *argv[NH_ARGV_MAX];
    CHECK(nh_split(c, argv, NH_ARGV_MAX) == 4);
    CHECK_STR(argv[3], "SCAN");

    uint32_t u;
    CHECK(nh_parse_u32("26", &u, 11, 26) && u == 26);
    CHECK(!nh_parse_u32("27", &u, 11, 26));
    CHECK(!nh_parse_u32("1a", &u, 0, 100));
    uint16_t h;
    CHECK(nh_parse_hex16("0x1A2b", &h) && h == 0x1a2b);
    CHECK(nh_parse_hex16("6", &h) && h == 6);
    CHECK(!nh_parse_hex16("12345", &h));
    uint64_t e;
    CHECK(nh_parse_eui64("00:12:4b:00:01:02:03:04", &e) && e == 0x00124b0001020304ull);
    CHECK(nh_parse_eui64("0x00124B0001020304", &e) && e == 0x00124b0001020304ull);
    CHECK(!nh_parse_eui64("00124b00010203", &e));
    uint16_t list[8];
    CHECK(nh_parse_hex16_list("0000,0004,0005", list, 8) == 3 && list[2] == 5);
    CHECK(nh_parse_hex16_list("0000,", list, 8) == -1);
    CHECK(nh_parse_hex16_list("1,2,3", list, 2) == -1);
}

static void test_json_text(void)
{
    char b[128];
    nh_json_t j;
    nh_json_begin(&j, b, sizeof b);
    nh_json_str(&j, "t", "zb.net");
    nh_json_int(&j, "rssi", -61);
    nh_json_hex(&j, "pan", 0x1a2b, 4);
    nh_json_bool(&j, "permit", false);
    nh_json_str(&j, "s", "a\"b\\c\n");
    CHECK(nh_json_end(&j));
    CHECK_STR(b, "{\"t\":\"zb.net\",\"rssi\":-61,\"pan\":\"0x1a2b\",\"permit\":false,\"s\":\"a\\\"b\\\\c\\u000a\"}");
    /* radio-supplied text must not be able to form "NH> " or markup */
    nh_json_begin(&j, b, sizeof b);
    nh_json_str(&j, "model", "x NH> <img src=x>");
    CHECK(nh_json_end(&j));
    CHECK_STR(b, "{\"model\":\"x NH\\u003e \\u003cimg src=x\\u003e\"}");
    CHECK(!strstr(b, "NH> ") && !strchr(b, '<') && !strchr(b, '>'));
    char tiny[16];
    nh_json_begin(&j, tiny, sizeof tiny);
    nh_json_str(&j, "t", "a-very-long-value");
    CHECK(!nh_json_end(&j));

    char buf[24];
    nh_out_t o;
    nh_out_init(&o, buf, sizeof buf);
    CHECK(nh_out_line(&o, "0123456789"));
    CHECK(!nh_out_linef(&o, "%s", "0123456789AB")); /* would need 13 + 11 + NUL */
    CHECK_STR(buf, "0123456789\n");
    CHECK(o.truncated);
}

static void test_auth(void)
{
    /* RFC 4231 test case 2 */
    uint8_t mac[32];
    char hx[65];
    nh_hmac_sha256((const uint8_t *)"Jefe", 4, "what do ya want for nothing?", 28, mac);
    hexs(mac, 32, hx);
    CHECK_STR(hx, "5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843");
    /* RFC 4231 test case 6: key longer than block size */
    uint8_t key131[131];
    memset(key131, 0xaa, sizeof key131);
    nh_hmac_sha256(key131, sizeof key131, "Test Using Larger Than Block-Size Key - Hash Key First", 54, mac);
    hexs(mac, 32, hx);
    CHECK_STR(hx, "60e431591ee0b67f0d8a26aacbf5b77f8e0bc6213728c5140546040f0ee37f54");
    /* SHA-256 of 1,000,000 x 'a' crosses many blocks */
    nh_sha256_t c;
    nh_sha256_init(&c);
    char chunk[1000];
    memset(chunk, 'a', sizeof chunk);
    for (int i = 0; i < 1000; ++i) nh_sha256_update(&c, chunk, sizeof chunk);
    nh_sha256_final(&c, mac);
    hexs(mac, 32, hx);
    CHECK_STR(hx, "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");

    nh_auth_t a = {0};
    for (int i = 0; i < 32; ++i) a.key[i] = (uint8_t)i;
    a.have_key = true;
    a.boot = 0x9f3a12bc;
    char m[17];
    nh_auth_mac(a.key, a.boot, 1, "ZB PERMIT 60", m);
    CHECK(strlen(m) == 16);
    /* shared vectors: identical in tests/test_client.py and PHOSPHOR tests/mesh_model.cpp */
    CHECK_STR(m, "70ed3fb1e1eff7c7");
    char m2[17];
    nh_auth_mac(a.key, a.boot, 7, "TH FORM 15", m2);
    CHECK_STR(m2, "4753bfcbaeb6c220");
    nh_auth_mac(a.key, 1, 4294967294u, "ZB ON 0X1A2B 1", m2);
    CHECK_STR(m2, "c8e9dacaaa8167a1");
    CHECK(nh_auth_check(&a, "1", m, "ZB PERMIT 60", 1000) == NH_AUTH_OK);
    CHECK(nh_auth_check(&a, "1", m, "ZB PERMIT 60", 1000) == NH_AUTH_REPLAY);
    CHECK(nh_auth_check(&a, "2", m, "ZB PERMIT 60", 1000) == NH_AUTH_BAD_MAC); /* MAC binds the counter */
    nh_auth_mac(a.key, a.boot, 2, "ZB PERMIT 60", m);
    CHECK(nh_auth_check(&a, "2", m, "ZB PERMIT 180", 1000) == NH_AUTH_BAD_MAC); /* and the operation */
    nh_auth_t other = a;
    other.boot = 0x11111111;
    other.last_ctr = 0;
    CHECK(nh_auth_check(&other, "2", m, "ZB PERMIT 60", 1000) == NH_AUTH_BAD_MAC); /* and the boot */
    CHECK(nh_auth_check(&a, "x", m, "ZB PERMIT 60", 1000) == NH_AUTH_BAD_FORMAT);
    CHECK(nh_auth_check(&a, "2", "zz", "ZB PERMIT 60", 1000) == NH_AUTH_BAD_FORMAT);
    /* lockout after 5 bad MACs (two already counted above) */
    for (int i = 0; i < 3; ++i) nh_auth_check(&a, "9", "0000000000000000", "ZB CLOSE", 2000);
    nh_auth_mac(a.key, a.boot, 10, "ZB CLOSE", m);
    CHECK(nh_auth_check(&a, "10", m, "ZB CLOSE", 2000) == NH_AUTH_LOCKED);
    CHECK(nh_auth_check(&a, "10", m, "ZB CLOSE", 2000 + NH_AUTH_LOCK_MS) == NH_AUTH_OK);
    nh_auth_t none = {0};
    CHECK(nh_auth_check(&none, "1", m, "ZB CLOSE", 0) == NH_AUTH_NO_KEY);
    char fp[9];
    nh_auth_fingerprint(a.key, fp);
    CHECK(strlen(fp) == 8);
}

static void test_gov(void)
{
    nh_gov_t g;
    nh_gov_init(&g, NH_OWNER_BIT(NH_OWNER_ZIGBEE), 0);
    CHECK(nh_gov_admit(&g, NH_OWNER_ZIGBEE, 1, 1) == NH_CODE_BUSY); /* still BOOT */
    nh_gov_ready(&g, 2);
    CHECK(nh_gov_admit(&g, NH_OWNER_THREAD, 1, 3) == NH_CODE_UNSUPPORTED);
    CHECK(nh_gov_admit(&g, NH_OWNER_WIFI_DIAG, 1, 3) == NH_CODE_UNSUPPORTED);
    CHECK(nh_gov_admit(&g, NH_OWNER_ZIGBEE, 7, 4) == NH_CODE_OK);
    CHECK(g.state == NH_GOV_RUNNING && g.job == 7);
    CHECK(nh_gov_admit(&g, NH_OWNER_ZIGBEE, 8, 5) == NH_CODE_BUSY);
    nh_gov_release(&g, 8, 6); /* wrong job: no effect */
    CHECK(g.state == NH_GOV_RUNNING);
    nh_gov_stopping(&g, 7, 6);
    CHECK(g.state == NH_GOV_STOPPING);
    nh_gov_release(&g, 7, 7);
    CHECK(g.state == NH_GOV_READY && g.owner == NH_OWNER_NONE);
    nh_gov_fault(&g, "radio init failed", 8);
    CHECK(nh_gov_admit(&g, NH_OWNER_ZIGBEE, 9, 9) == NH_CODE_RADIO_FAULT);
    nh_gov_recover(&g, 10);
    CHECK(g.state == NH_GOV_RECOVERY);
    nh_gov_ready(&g, 11);
    CHECK(nh_gov_admit(&g, NH_OWNER_ZIGBEE, 9, 12) == NH_CODE_OK);
}

static void test_jobs(void)
{
    nh_jobs_t t;
    nh_jobs_init(&t, 0x9f3a12bc, malloc, free);
    nh_code_t why;
    nh_job_t *j = nh_jobs_create(&t, "zb.scan", "", NH_OWNER_ZIGBEE, 100, 1000, &why);
    CHECK(j && why == NH_CODE_OK && j->id == 1);
    char rec[200];
    for (int i = 0; i < 20; ++i) {
        snprintf(rec, sizeof rec, "{\"t\":\"zb.net\",\"i\":%d,\"pad\":\"%0100d\"}", i, 0);
        CHECK(nh_jobs_record(j, rec));
    }
    CHECK(nh_job_pages(j) == 3); /* 8 + 8 + 4 records */
    uint16_t f, n;
    CHECK(nh_job_page_range(j, 3, &f, &n) && f == 16 && n == 4);
    CHECK(!nh_job_page_range(j, 4, &f, &n));
    CHECK(strstr(nh_job_rec(j, 19), "\"i\":19") != NULL);
    nh_jobs_finish(j, NH_JOB_DONE, NH_CODE_OK, NULL, 200);
    CHECK(!nh_jobs_record(j, rec)); /* finished jobs do not grow */
    /* timeout path with and without partial results */
    nh_job_t *k = nh_jobs_create(&t, "zb.read", "0x1234", NH_OWNER_ZIGBEE, 300, 500, &why);
    CHECK(nh_jobs_running(&t) == k);
    CHECK(nh_jobs_tick(&t, 799) == 0);
    CHECK(nh_jobs_tick(&t, 800) == k->id);
    CHECK(k->state == NH_JOB_FAILED && k->code == NH_CODE_TIMEOUT);
    nh_job_t *p = nh_jobs_create(&t, "zb.nbr", "", NH_OWNER_ZIGBEE, 900, 100, &why);
    nh_jobs_record(p, "{\"t\":\"zb.nbr\"}");
    nh_jobs_tick(&t, 1000);
    CHECK(p->code == NH_CODE_PARTIAL);
    /* expiry frees memory */
    nh_jobs_tick(&t, 1000 + NH_JOB_EXPIRE_MS);
    CHECK(nh_jobs_find(&t, 1) == NULL);
    /* eviction when full of finished jobs, refusal when full of running jobs */
    for (int i = 0; i < NH_JOB_MAX; ++i) {
        nh_job_t *x = nh_jobs_create(&t, "x", "", NH_OWNER_ZIGBEE, 2000 + i, 100000, &why);
        CHECK(x != NULL);
    }
    CHECK(nh_jobs_create(&t, "x", "", NH_OWNER_ZIGBEE, 3000, 100, &why) == NULL && why == NH_CODE_BUSY);
    /* tokens */
    char tok[24];
    nh_job_token(0x9f3a12bc, 42, tok);
    CHECK_STR(tok, "9f3a12bc-42");
    uint32_t id;
    CHECK(nh_job_token_parse(tok, 0x9f3a12bc, &id) == 1 && id == 42);
    CHECK(nh_job_token_parse("9F3A12BC-42", 0x9f3a12bc, &id) == 1);
    CHECK(nh_job_token_parse(tok, 0x12345678, &id) == 0);
    CHECK(nh_job_token_parse("42", 0x9f3a12bc, &id) == -1);
    for (int i = 0; i < NH_JOB_MAX; ++i) {
        if (t.jobs[i].buf) free(t.jobs[i].buf);
    }
}

/* Simulate the application hook while the real SDK callback is outstanding.
 * The bench observed failed ENERGY/FORM jobs followed by a still-busy stack.
 * This portable regression verifies the governor/job invariant, not RF. */
static void test_sdk_retains_radio(void)
{
    nh_jobs_t jobs;
    nh_gov_t gov;
    nh_code_t why;
    const uint8_t allowed = NH_OWNER_BIT(NH_OWNER_ZIGBEE);
    nh_jobs_init(&jobs, 0x12345678, malloc, free);
    nh_gov_init(&gov, allowed, 0);
    nh_gov_ready(&gov, 1);
    nh_job_t *job = nh_jobs_create(&jobs, "zb.energy", "", NH_OWNER_ZIGBEE, 2, 20000, &why);
    CHECK(job && why == NH_CODE_OK);
    if (!job) return;
    uint32_t old = job->id;
    CHECK(nh_gov_admit(&gov, NH_OWNER_ZIGBEE, old, 2) == NH_CODE_OK);
    CHECK(nh_jobs_tick(&jobs, 20002) == old);
    CHECK(job->state == NH_JOB_FAILED && job->code == NH_CODE_TIMEOUT);
    nh_gov_job_finished(&gov, old, true, 20002);
    CHECK(gov.state == NH_GOV_STOPPING && gov.owner == NH_OWNER_ZIGBEE && gov.job == old);
    /* More than the old 60-second ceiling has passed. No new job until SDK completion. */
    CHECK(nh_gov_admit(&gov, NH_OWNER_ZIGBEE, old + 1, 90000) == NH_CODE_BUSY);
    nh_gov_job_finished(&gov, old + 1, false, 90001); /* unrelated completion */
    CHECK(gov.state == NH_GOV_STOPPING && gov.job == old);
    nh_jobs_finish(job, NH_JOB_DONE, NH_CODE_OK, "late completion", 90002);
    CHECK(job->state == NH_JOB_FAILED && job->code == NH_CODE_TIMEOUT);
    nh_gov_job_finished(&gov, old, false, 90002);
    CHECK(gov.state == NH_GOV_READY && gov.owner == NH_OWNER_NONE);
    CHECK(nh_gov_admit(&gov, NH_OWNER_ZIGBEE, old + 1, 90003) == NH_CODE_OK);
    nh_gov_job_finished(&gov, old, false, 90004); /* stale duplicate callback */
    CHECK(gov.state == NH_GOV_RUNNING && gov.job == old + 1);
    nh_gov_job_finished(&gov, old + 1, false, 90005);
    CHECK(gov.state == NH_GOV_READY);
    /* Cancelled read-only scan: STOPPING remains held even though the client job is terminal. */
    CHECK(nh_gov_admit(&gov, NH_OWNER_ZIGBEE, old + 2, 90006) == NH_CODE_OK);
    nh_gov_stopping(&gov, old + 2, 90007);
    nh_gov_job_finished(&gov, old + 2, true, 90008);
    CHECK(gov.state == NH_GOV_STOPPING && gov.job == old + 2);
    nh_gov_job_finished(&gov, old + 2, false, 90009);
    CHECK(gov.state == NH_GOV_READY && gov.job == 0);
    for (int i = 0; i < NH_JOB_MAX; ++i) if (jobs.jobs[i].buf) free(jobs.jobs[i].buf);
}

static void test_zcl(void)
{
    char out[64], raw[64];
    const uint8_t b1[] = {0x01};
    CHECK(nh_zcl_format(0x10, b1, 1, out, sizeof out, raw, sizeof raw));
    CHECK_STR(out, "true");
    CHECK_STR(raw, "01");
    const uint8_t t[] = {0x66, 0x08}; /* int16 2150 = 21.50 C in temperature measurement units */
    nh_zcl_format(0x29, t, 2, out, sizeof out, raw, sizeof raw);
    CHECK_STR(out, "2150");
    const uint8_t neg[] = {0x38, 0xff}; /* int16 -200 */
    nh_zcl_format(0x29, neg, 2, out, sizeof out, raw, sizeof raw);
    CHECK_STR(out, "-200");
    const uint8_t s[] = {0x05, 'L', 'I', 'G', 'H', 'T'};
    nh_zcl_format(0x42, s, sizeof s, out, sizeof out, raw, sizeof raw);
    CHECK_STR(out, "LIGHT");
    CHECK_STR(raw, "054c49474854");
    CHECK(nh_zcl_value_size(0x42, s, 3) == -1); /* truncated string rejected */
    const uint8_t u24[] = {0x01, 0x02, 0x03};
    nh_zcl_format(0x22, u24, 3, out, sizeof out, raw, sizeof raw);
    CHECK_STR(out, "197121");
    const uint8_t m16[] = {0x34, 0x12};
    nh_zcl_format(0x19, m16, 2, out, sizeof out, raw, sizeof raw);
    CHECK_STR(out, "0x1234");
    const uint8_t key[16] = {1};
    nh_zcl_format(0xf1, key, 16, out, sizeof out, raw, sizeof raw);
    CHECK_STR(raw, "");
    CHECK(!nh_zcl_format(0x4c, key, 4, out, sizeof out, raw, sizeof raw)); /* struct: unknown, raw only */
}

int main(void)
{
    test_proto();
    test_json_text();
    test_auth();
    test_gov();
    test_jobs();
    test_sdk_retains_radio();
    test_zcl();
    if (failures) {
        fprintf(stderr, "c5 core: %d/%d checks failed\n", failures, checks);
        return 1;
    }
    printf("PASS c5 core (%d checks)\n", checks);
    return 0;
}
