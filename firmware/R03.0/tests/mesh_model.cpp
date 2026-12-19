#include "../src/MeshProtocol.h"
#include "../src/C5Frame.h"
#include <cassert>
#include <cstdio>
#include <cstring>
using namespace NH::Mesh;

static void signer() {
  uint8_t key[32];
  for (int i = 0; i < 32; ++i) key[i] = uint8_t(i);
  char m[17];
  // shared vectors: firmware/c5/tests/test_core.c and test_client.py
  assert(mac16(key, "9f3a12bc", 1, "ZB PERMIT 60", m) && !strcmp(m, "70ed3fb1e1eff7c7"));
  assert(mac16(key, "9F3A12BC", 7, "TH FORM 15", m) && !strcmp(m, "4753bfcbaeb6c220"));
  assert(mac16(key, "00000001", 4294967294u, "ZB ON 0X1A2B 1", m) && !strcmp(m, "c8e9dacaaa8167a1"));
  assert(!mac16(key, "9f3a12b", 1, "ZB CLOSE", m) && !mac16(key, "9f3a12bz", 1, "ZB CLOSE", m));
  // RFC 4231 case 2 through the same HMAC
  uint8_t out[32];
  hmacSha256((const uint8_t*)"Jefe", 4, "what do ya want for nothing?", 28, out);
  char hx[65];
  for (int i = 0; i < 32; ++i) snprintf(hx + 2 * i, 3, "%02x", out[i]);
  assert(!strcmp(hx, "5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843"));
  char c[64];
  assert(canonical("  zb   permit 60 ", c, sizeof c) && !strcmp(c, "ZB PERMIT 60"));
  assert(!canonical("ZB\tPERMIT", c, sizeof c) && !canonical("", c, sizeof c));
  char fp[9];
  fingerprint(key, fp);
  assert(strlen(fp) == 8);
}

static void allowlist() {
  const char* ok[] = {
      "MESH CAPS", "MESH STATUS", "MESH START ZB SCAN", "MESH START TH ENERGY", "MESH START ZB INTERVIEW 0X1A2B",
      "MESH START ZB READ 0X1A2B 1 0X0006 0X0000", "MESH START ZB READ 1A2B 11 0402 0000,0001,0002",
      "MESH START ZB NBR 0X0000", "MESH START TH PING FD00:DB8:A0::1 4", "MESH START TH SERVICE FE80::1234",
      "MESH POLL 9F3A12BC-7", "MESH PAGE 9F3A12BC-7 2", "MESH CANCEL 9F3A12BC-12", "MESH ZB DEVICES",
      "MESH ZB DEVICES 2", "MESH ZB DEVICE 0X1A2B", "MESH ZB NEIGHBORS", "MESH ZB REPORTS 1", "MESH TH ROUTERS",
      "MESH TH ADDRS", "MESH TH BR", "MESH X 12 70ED3FB1E1EFF7C7 ZB PERMIT 60", "MESH X 1 0123456789ABCDEF TH FORM 15",
      "MESH X 3 0123456789ABCDEF ZB REPORT 0X1A2B 1 0X0402 0X0000 10 300",
      "MESH X 4 0123456789ABCDEF ZB REMOVE 0X00124B0001020304", "MESH X 5 0123456789ABCDEF TH JOIN"};
  for (auto c : ok) { if (!commandAllowed(c)) { printf("rejected valid: %s\n", c); assert(false); } }
  const char* bad[] = {
      "MESH", "MESH caps", "MESH  CAPS", "MESH CAPS ", "MESH CAPS; REBOOT", "MESH START ZB FORM 15",
      "MESH START ZB PERMIT 60", "MESH START ZB SCAN NOW", "MESH START XX SCAN", "MESH START ZB READ 0X1A2B 1 0X0006",
      "MESH START ZB READ 0X1A2B 1 0X0006 0X0000,", "MESH START ZB READ 0X12345 1 0X0006 0X0000",
      "MESH START TH PING NOT-AN-ADDRESS", "MESH POLL 9F3A12BC", "MESH POLL 9f3a12bc-7", "MESH PAGE 9F3A12BC-7",
      "MESH ZB DEVICE", "MESH ZB SECRETS", "MESH TH DATASET", "MESH X 12 70ed3fb1e1eff7c7 ZB PERMIT 60",
      "MESH X 12 70ED3FB1E1EFF7C7 ZB SCAN", "MESH X 12 70ED3FB1 ZB PERMIT 60", "MESH X -1 70ED3FB1E1EFF7C7 ZB CLOSE",
      "MESH X 12 70ED3FB1E1EFF7C7 ZB PERMIT 60 EXTRA", "MESH DO ZB PERMIT 60", "MESH START ZB SCAN\nPING",
      "MESH START TH PING FD00::1 100", "MESH START ZB READ 0X1A2B 1 0X0006 1,2,3,4,5,6,7,8,9"};
  for (auto c : bad) { if (commandAllowed(c)) { printf("accepted invalid: %s\n", c); assert(false); } }
  // routed through the existing S3 allowlist
  assert(NH::allowedC5("MESH CAPS") && NH::allowedC5("PING") && !NH::allowedC5("MESH DO ZB CLOSE"));
  assert(mutationAllowed("ZB PERMIT 60") && mutationAllowed("TH LEAVE") && !mutationAllowed("ZB SCAN") &&
         !mutationAllowed("zb permit 60") && !mutationAllowed("ZB ON 0X1A2B"));
}

static void json() {
  const char* l = "{\"t\":\"zb.net\",\"ch\":15,\"pan\":\"0x1a2b\",\"rssi\":-61,\"permit\":false,\"s\":\"a\\\"b\\\\c\\u0041\\u000a\"}";
  char v[32];
  assert(field(l, "t", v, sizeof v) && !strcmp(v, "zb.net"));
  assert(field(l, "pan", v, sizeof v) && !strcmp(v, "0x1a2b"));
  assert(field(l, "s", v, sizeof v) && !strcmp(v, "a\"b\\cA."));
  uint32_t u = 0; int32_t i = 0; bool b = true;
  assert(fieldU32(l, "ch", u) && u == 15 && fieldInt(l, "rssi", i) && i == -61 && fieldBool(l, "permit", b) && !b);
  assert(!field(l, "missing", v, sizeof v) && !fieldU32(l, "rssi", u) && !field("not json", "t", v, sizeof v));
  assert(!field("{\"t\":\"unterminated", "t", v, sizeof v));
  char tiny[4];
  assert(field(l, "t", tiny, sizeof tiny) && !strcmp(tiny, "zb."));  // bounded copy
  char s[8];
  shortText("0x1a2b", s, sizeof s);
  assert(!strcmp(s, "1A2B"));
}

static const char* CAPS =
    "{\"v\":1,\"t\":\"hdr\",\"op\":\"caps\",\"ok\":true,\"code\":\"OK\",\"boot\":\"9f3a12bc\",\"seq\":1,\"up\":5000,\"fw\":\"v8.0.0-mesh-zigbee\",\"profile\":\"zigbee\"}\n"
    "{\"t\":\"caps\",\"schema\":1,\"profile\":\"zigbee\",\"fw\":\"v8.0.0-mesh-zigbee\",\"boot\":\"9f3a12bc\",\"proto\":\"zb\",\"features\":\"zb.status zb.scan zb.read\",\"auth\":\"hmac-sha256-64\",\"key\":true,\"ctr\":3,\"limits\":\"cmd=115\"}\n";

static void model() {
  Model m;
  assert(m.peer(0) == Peer::Waiting);
  assert(!m.apply("PONG FROM ESP32-C5\n", 100, true) && m.peer(100) == Peer::Offline);  // legacy firmware
  // A complete non-NH-MESH frame proves the C5 is reachable: UNSUPPORTED, not a transport failure.
  assert(m.foreign && !strcmp(m.foreignText, "PONG FROM ESP32-C5") && !strcmp(m.failText, "not NH-MESH"));
  assert(m.state(100, "zb") == Model::State::Unsupported && m.state(100, "th") == Model::State::Unsupported);
  assert(m.capsRetryMs() == 60000u && !m.wantsStatus());
  {
    Model e;  // the real answer of a narrower C5 image (Gate 0, 2026-12-17)
    assert(!e.apply("ERR UNKNOWN OR UNAVAILABLE COMMAND\n", 50, true) && e.foreign);
    assert(!strcmp(e.foreignText, "ERR UNKNOWN OR UNAVAILABLE COMM") && e.state(50, "zb") == Model::State::Unsupported);
    e.transportFail(60, "RECV RESET E104");  // a later socket failure is a transport failure again
    assert(!e.foreign && !e.foreignText[0] && e.state(60, "zb") == Model::State::Offline && e.capsRetryMs() == 10000u && e.wantsStatus());
    Model u; assert(!u.apply("\x01odd\x7f\n", 70, true) && !strcmp(u.foreignText, ".odd."));
    Model t; assert(!t.apply("ERR UNKNOWN\n", 80, false) && !t.foreign && !strcmp(t.failText, "incomplete frame"));  // truncated: transport
    Model h; assert(!h.apply("{\"t\":\"hdr\",\"v\":2}\n", 90, true) && !h.foreign && !strcmp(h.failText, "bad header"));
  }
  assert(m.apply(CAPS, 1000, true));
  assert(!m.foreign && m.state(1000, "zb") != Model::State::Unsupported);  // a real NH-MESH header clears the legacy verdict
  assert(m.capsSeen && m.runs("zb") && !m.runs("th") && m.c5Key && m.c5Ctr == 3 && !strcmp(m.boot, "9f3a12bc"));
  assert(m.hasFeature("zb.scan") && m.hasFeature("zb.read") && !m.hasFeature("zb.re") && !m.hasFeature("th.scan"));
  assert(m.peer(1000) == Peer::Online && m.peer(1000 + Model::FRESH_MS + 1) == Peer::Stale);
  assert(m.capsFresh(60000) && !m.capsFresh(61001));
  const char* status =
      "{\"v\":1,\"t\":\"hdr\",\"op\":\"status\",\"ok\":true,\"code\":\"OK\",\"boot\":\"9f3a12bc\",\"seq\":2}\n"
      "{\"t\":\"status\",\"gov\":\"READY\",\"owner\":\"NONE\",\"heap\":120000,\"heap_min\":90000,\"heap_blk\":60000,\"psram\":0,\"reset\":1}\n"
      "{\"t\":\"wifi\",\"up\":true,\"ip\":\"10.0.0.92\",\"rssi\":-55,\"ch\":6,\"reconnects\":0,\"reason\":0,\"coex\":true}\n"
      "{\"t\":\"zb.state\",\"stack\":\"ready\",\"role\":\"zc\",\"net\":\"formed\",\"ch\":15,\"pan\":\"0x1a2b\",\"xpan\":\"0x0011223344556677\",\"short\":\"0x0000\",\"ieee\":\"0x1122334455667788\",\"permit\":0,\"devices\":2,\"reports\":5,\"note\":\"network formed\"}\n";
  assert(m.apply(status, 2000, true));
  assert(!strcmp(m.gov, "READY") && m.heap == 120000 && m.wifiUp && m.wifiRssi == -55);
  assert(!strcmp(m.zbNet, "formed") && m.zbCh == 15 && !strcmp(m.zbPan, "1A2B") && m.zbDevices == 2 && m.zbReports == 5);
  // job lifecycle
  const char* started =
      "{\"v\":1,\"t\":\"hdr\",\"op\":\"start\",\"ok\":true,\"code\":\"OK\",\"boot\":\"9f3a12bc\",\"seq\":3}\n"
      "{\"t\":\"job\",\"job\":\"9f3a12bc-4\",\"op\":\"zb.scan\",\"args\":\"ch 11-26\",\"state\":\"running\",\"code\":\"OK\",\"records\":0,\"pages\":0,\"age\":3,\"mut\":false}\n";
  assert(m.apply(started, 3000, true) && m.jobRunning() && !strcmp(m.job, "9f3a12bc-4"));
  const char* page =
      "{\"v\":1,\"t\":\"hdr\",\"op\":\"page\",\"ok\":true,\"code\":\"OK\",\"boot\":\"9f3a12bc\",\"seq\":5}\n"
      "{\"t\":\"job\",\"job\":\"9f3a12bc-4\",\"op\":\"zb.scan\",\"state\":\"done\",\"code\":\"OK\",\"detail\":\"2 beacon(s)\",\"records\":2,\"pages\":1,\"age\":2500,\"mut\":false}\n"
      "{\"t\":\"zb.net\",\"src\":\"active\",\"beacon_req\":true,\"ch\":15,\"pan\":\"0x1a2b\",\"xpan\":\"0x0011223344556677\",\"router\":\"0x0000\",\"lqi\":200,\"rssi\":-61,\"permit\":false,\"rcap\":true,\"ecap\":true,\"stack\":2,\"upd\":0}\n"
      "{\"t\":\"zb.net\",\"src\":\"active\",\"beacon_req\":true,\"ch\":25,\"pan\":\"0xbeef\",\"xpan\":\"0x1111111111111111\",\"router\":\"0x0000\",\"lqi\":90,\"rssi\":-88,\"permit\":true,\"rcap\":true,\"ecap\":true,\"stack\":2,\"upd\":1}\n";
  assert(m.apply(page, 4000, true) && !m.jobRunning() && m.jobRecords == 2 && m.rowCount == 2);
  assert(strstr(m.rows[0].text, "CH15 PAN 1A2B -61 dBm L200") && strstr(m.rows[1].text, "OPEN"));
  // list replaces rows even when empty
  const char* empty =
      "{\"v\":1,\"t\":\"hdr\",\"op\":\"list\",\"ok\":true,\"code\":\"OK\",\"boot\":\"9f3a12bc\",\"seq\":6}\n"
      "{\"t\":\"page\",\"page\":1,\"pages\":1,\"total\":0}\n";
  assert(m.apply(empty, 4100, true) && m.rowCount == 0 && m.total == 0);
  const char* devs =
      "{\"v\":1,\"t\":\"hdr\",\"op\":\"list\",\"ok\":true,\"code\":\"OK\",\"boot\":\"9f3a12bc\",\"seq\":7}\n"
      "{\"t\":\"zb.dev\",\"ieee\":\"0x00124b0001020304\",\"short\":\"0x1a2b\",\"cap\":\"0x8e\",\"type\":\"zr\",\"state\":\"joined\",\"src\":\"annce\",\"seen_age\":1200,\"eps\":\"1,242\",\"interviewed\":true}\n"
      "{\"t\":\"page\",\"page\":1,\"pages\":1,\"total\":1}\n";
  assert(m.apply(devs, 4200, true) && m.rowCount == 1 && !strcmp(m.rows[0].key, "0x1a2b") && !strcmp(m.rows[0].kind, "zb.dev"));
  assert(strstr(m.rows[0].text, "1A2B zr  joined  EP 1,242"));
  // operation failure is not a transport failure
  const char* denied = "{\"v\":1,\"t\":\"hdr\",\"op\":\"x\",\"ok\":false,\"code\":\"DENIED\",\"detail\":\"authentication: BAD_MAC\",\"boot\":\"9f3a12bc\",\"seq\":8}\n";
  assert(m.apply(denied, 5000, true) && !m.lastOk && !strcmp(m.lastCode, "DENIED") && m.peer(5000) == Peer::Online);
  // C5 reboot invalidates caps and job
  const char* reboot = "{\"v\":1,\"t\":\"hdr\",\"op\":\"status\",\"ok\":true,\"code\":\"OK\",\"boot\":\"00c0ffee\",\"seq\":1}\n";
  assert(m.apply(reboot, 6000, true) && m.bootChanged && !m.capsSeen && !m.job[0] && !strcmp(m.boot, "00c0ffee"));
  // incomplete/truncated frames are transport failures
  assert(!m.apply(CAPS, 7000, false) && m.peer(7000) == Peer::Offline);
  assert(m.apply(CAPS, 8000, true) && m.peer(8000) == Peer::Online);
  // thread profile
  Model t;
  const char* th =
      "{\"v\":1,\"t\":\"hdr\",\"op\":\"status\",\"ok\":true,\"code\":\"OK\",\"boot\":\"12345678\",\"seq\":9,\"fw\":\"v8.0.0-mesh-thread\",\"profile\":\"thread\"}\n"
      "{\"t\":\"th.state\",\"stack\":\"ready\",\"role\":\"leader\",\"dataset\":true,\"ifup\":true,\"ext\":\"1122334455667788\",\"name\":\"NH-LAB-1A2B\",\"ch\":15,\"pan\":\"0xabcd\",\"xpan\":\"dead00beef00cafe\",\"rloc\":\"0x0400\",\"partition\":\"0x12345678\",\"leader_id\":1,\"br\":false}\n"
      "{\"t\":\"th.addr\",\"addr\":\"fd00:db8:a0:0:1234:5678:9abc:def0\",\"plen\":64,\"scope\":\"ml-eid\",\"origin\":\"thread\",\"pref\":true}\n";
  assert(t.apply(th, 100, true) && !strcmp(t.thRole, "leader") && t.thDataset && !strcmp(t.thPan, "ABCD") && !strcmp(t.thRloc, "0400"));
  assert(t.rowCount == 1 && strstr(t.rows[0].text, "ml-eid"));
}

// Regression: commands derived from C5 records (lowercase) must be normalized
// before they reach the uppercase-only allowlist that C5::start enforces.
static void derived() {
  Model m;
  const char* started =
      "{\"v\":1,\"t\":\"hdr\",\"op\":\"start\",\"ok\":true,\"code\":\"OK\",\"boot\":\"9f3a12bc\",\"seq\":3}\n"
      "{\"t\":\"job\",\"job\":\"9f3a12bc-4\",\"op\":\"zb.scan\",\"state\":\"running\",\"code\":\"OK\",\"records\":0,\"pages\":0,\"age\":3,\"mut\":false}\n";
  assert(m.apply(started, 1000, true) && !strcmp(m.job, "9f3a12bc-4"));
  char raw[64]; snprintf(raw, sizeof raw, "MESH POLL %s", m.job);
  assert(!NH::allowedC5(raw));  // the bug this guards against
  char cmd[64];
  assert(jobCommand("POLL", m.job, 0, cmd, sizeof cmd) && !strcmp(cmd, "MESH POLL 9F3A12BC-4") && NH::allowedC5(cmd));
  assert(jobCommand("PAGE", m.job, 2, cmd, sizeof cmd) && !strcmp(cmd, "MESH PAGE 9F3A12BC-4 2") && NH::allowedC5(cmd));
  assert(jobCommand("CANCEL", m.job, 0, cmd, sizeof cmd) && !strcmp(cmd, "MESH CANCEL 9F3A12BC-4"));
  assert(!jobCommand("POLL", "9f3a12bc", 0, cmd, sizeof cmd) && !cmd[0]);
  assert(!jobCommand("POLL", "9f3a12bc-4 ZB LEAVE", 0, cmd, sizeof cmd) && !cmd[0]);
  assert(!jobCommand("POLL", "zz3a12bc-4", 0, cmd, sizeof cmd));
  assert(!jobCommand("POLL", "9f3a12bc-4", 0, cmd, 12) && !cmd[0]);  // would truncate
  char dev[12];
  assert(shortArg("0x1a2b", dev, sizeof dev) && !strcmp(dev, "0X1A2B"));
  assert(shortArg("0X00ff", dev, sizeof dev) && !strcmp(dev, "0X00FF"));
  assert(shortArg("1A2B", dev, sizeof dev) && !strcmp(dev, "0X1A2B"));
  assert(!shortArg("0x", dev, sizeof dev) && !dev[0]);
  assert(!shortArg("0x1a2b3", dev, sizeof dev));
  assert(!shortArg("0xzz", dev, sizeof dev));
  snprintf(cmd, sizeof cmd, "MESH ZB DEVICE %s", dev);
  assert(shortArg("0x1a2b", dev, sizeof dev));
  snprintf(cmd, sizeof cmd, "MESH ZB DEVICE %s", dev);
  assert(NH::allowedC5(cmd));
  snprintf(cmd, sizeof cmd, "MESH ZB DEVICE %s", "0x1a2b");
  assert(!NH::allowedC5(cmd));  // the second bug this guards against
}

// Review fixes: a synchronous signed reply drops an older job; escaped
// brackets from radio text never decode into a prompt.
static void reviewFixes() {
  Model m;
  const char* started =
      "{\"v\":1,\"t\":\"hdr\",\"op\":\"start\",\"ok\":true,\"code\":\"OK\",\"boot\":\"9f3a12bc\",\"seq\":3}\n"
      "{\"t\":\"job\",\"job\":\"9f3a12bc-4\",\"op\":\"zb.scan\",\"state\":\"done\",\"code\":\"OK\",\"records\":2,\"pages\":1,\"age\":3,\"mut\":false}\n";
  assert(m.apply(started, 1000, true) && m.job[0] && m.jobPages == 1);
  const char* permit =
      "{\"v\":1,\"t\":\"hdr\",\"op\":\"x\",\"ok\":true,\"code\":\"OK\",\"boot\":\"9f3a12bc\",\"seq\":4}\n"
      "{\"t\":\"zb.permit\",\"seconds\":60}\n";
  assert(m.apply(permit, 2000, true) && !m.job[0] && m.jobPages == 0 && !m.jobRunning());
  const char* formed =
      "{\"v\":1,\"t\":\"hdr\",\"op\":\"x\",\"ok\":true,\"code\":\"OK\",\"boot\":\"9f3a12bc\",\"seq\":5}\n"
      "{\"t\":\"job\",\"job\":\"9f3a12bc-5\",\"op\":\"zb.form\",\"state\":\"running\",\"code\":\"OK\",\"records\":0,\"pages\":0,\"age\":1,\"mut\":true}\n";
  assert(m.apply(formed, 3000, true) && !strcmp(m.job, "9f3a12bc-5") && m.jobRunning());
  m.forgetJob();
  assert(!m.job[0] && !m.jobRunning());
  char out[32];
  assert(field("{\"name\":\"x NH\\u003e \\u003cb\\u003e\"}", "name", out, sizeof out) && !strcmp(out, "x NH. .b."));
  assert(!strstr(out, "NH> "));
}

// Regression: a peer that already reported real Zigbee CAPS, then answers a complete
// non-mesh frame (reflash, or its mesh stack dropping out), must not keep showing the
// stale profile as live, and must resume capability rediscovery once marked foreign.
static void foreignAfterCaps() {
  Model m;
  assert(m.apply(CAPS, 1000, true) && m.capsSeen && m.runs("zb") && m.zbSeen == false);
  const char* zb =
      "{\"v\":1,\"t\":\"hdr\",\"op\":\"status\",\"ok\":true,\"code\":\"OK\",\"boot\":\"9f3a12bc\",\"seq\":2}\n"
      "{\"t\":\"status\",\"gov\":\"READY\",\"owner\":\"NONE\",\"heap\":120000,\"heap_min\":90000}\n"
      "{\"t\":\"zb.state\",\"stack\":\"ready\",\"net\":\"formed\",\"ch\":15,\"pan\":\"0x1a2b\",\"devices\":2,\"reports\":5}\n";
  assert(m.apply(zb, 1500, true) && m.zbSeen && m.statusSeen);
  assert(m.state(1500, "zb") == Model::State::Attached);  // a live, learned profile
  // The C5 now answers a well-formed non-NH-MESH frame (reflashed, or dropped its mesh stack).
  assert(!m.apply("ERR UNKNOWN OR UNAVAILABLE COMMAND\n", 2000, true) && m.foreign);
  assert(!m.capsSeen && !m.zbSeen && !m.statusSeen && !m.proto[0] && !m.profile[0]);  // nothing stale left to render
  assert(m.state(2000, "zb") == Model::State::Unsupported);  // not Attached from stale data
  assert(m.capsRetryMs() == 60000u && !m.wantsStatus());  // rediscovery backed off, status polling paused
  // A later successful CAPS recovers cleanly, as if freshly discovered -- and critically,
  // the window between the fresh CAPS and the fresh status/zb.state must not read back
  // the stale pre-foreign profile (GPT caught this: zbNet/gov survived the first fix).
  assert(m.apply(CAPS, 3000, true) && !m.foreign && m.capsSeen && m.runs("zb"));
  assert(!m.zbNet[0] && !m.gov[0]);  // no stale value to misread as still-attached
  assert(m.state(3000, "zb") == Model::State::Ready);  // capability known, network status not yet
  assert(m.apply(zb, 3500, true) && m.state(3500, "zb") == Model::State::Attached);
}

static void states() {
  using S = Model::State;
  Model m;
  assert(m.state(0, "zb") == S::Waiting);
  const char* caps =
      "{\"v\":1,\"t\":\"hdr\",\"op\":\"caps\",\"ok\":true,\"code\":\"OK\",\"boot\":\"9f3a12bc\",\"seq\":1}\n"
      "{\"t\":\"caps\",\"profile\":\"zigbee\",\"proto\":\"zb\",\"key\":true,\"ctr\":0}\n";
  assert(m.apply(caps, 1000, true));
  assert(m.state(1000, "th") == S::Unsupported);
  assert(m.state(1000, "zb") == S::Ready);
  auto status = [&](const char* gov, const char* owner, const char* job, const char* stack, const char* net, uint32_t at) {
    char b[600];
    snprintf(b, sizeof b,
             "{\"v\":1,\"t\":\"hdr\",\"op\":\"status\",\"ok\":true,\"code\":\"OK\",\"boot\":\"9f3a12bc\",\"seq\":2}\n"
             "{\"t\":\"status\",\"gov\":\"%s\",\"owner\":\"%s\"%s%s%s}\n"
             "{\"t\":\"zb.state\",\"stack\":\"%s\",\"net\":\"%s\"}\n",
             gov, owner, job[0] ? ",\"job\":\"" : "", job, job[0] ? "\"" : "", stack, net);
    assert(m.apply(b, at, true));
  };
  status("READY", "NONE", "", "ready", "formed", 2000);
  assert(m.state(2000, "zb") == S::Attached);
  status("RUNNING", "ZIGBEE", "9f3a12bc-3", "ready", "formed", 3000);
  assert(m.state(3000, "zb") == S::Scanning);
  status("STOPPING", "NONE", "", "ready", "none", 4000);
  assert(m.state(4000, "zb") == S::Busy);
  status("FAULT", "NONE", "", "fault", "none", 5000);
  assert(m.state(5000, "zb") == S::Fault);
  status("READY", "NONE", "", "ready", "none", 6000);
  assert(m.state(6000, "zb") == S::Ready);
  assert(m.state(6000 + 45000, "zb") == S::Stale);
  assert(!strcmp(Model::stateName(S::Unsupported), "UNSUPPORTED"));
  // Regression (ARGUS P1A audit, 19 Dec 2026): an explicit stack=="init" must not read back as
  // Ready just because none of Fault/Scanning/Busy/Attached matched -- it is its own real state,
  // distinct from both Ready and from never-yet-observed (stack=="", tested above as Ready).
  Model init;
  const char* capsInit =
      "{\"v\":1,\"t\":\"hdr\",\"op\":\"caps\",\"ok\":true,\"code\":\"OK\",\"boot\":\"9f3a12bc\",\"seq\":1}\n"
      "{\"t\":\"caps\",\"profile\":\"thread\",\"proto\":\"th\",\"key\":false,\"ctr\":0}\n";
  assert(init.apply(capsInit, 7000, true) && init.state(7000, "th") == S::Ready);  // stack never observed: still Ready
  const char* thInit =
      "{\"v\":1,\"t\":\"hdr\",\"op\":\"status\",\"ok\":true,\"code\":\"OK\",\"boot\":\"9f3a12bc\",\"seq\":2}\n"
      "{\"t\":\"th.state\",\"stack\":\"init\",\"role\":\"disabled\"}\n";
  assert(init.apply(thInit, 7100, true) && !strcmp(init.thStack, "init"));
  assert(init.state(7100, "th") == S::Waiting);  // explicit init: not Ready
}

int main() {
  states();
  reviewFixes();
  signer();
  allowlist();
  json();
  model();
  foreignAfterCaps();
  derived();
  puts("NH-MESH signer vectors, forwarding allowlist, JSON fields and view-model transition and derived-command tests passed");
}
