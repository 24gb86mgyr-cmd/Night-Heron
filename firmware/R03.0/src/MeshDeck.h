#pragma once
// PHOSPHOR MESH instrument (carousel position 15, "ZIGBEE/THREAD").
//
// Included by main.cpp inside the display section (it uses the Console
// drawing helpers and the shared C5 request path). Design rules:
//  * One bounded C5 request at a time through the existing C5:: client, which
//    already owns heartbeat yielding, timeouts and framing. Nothing here opens
//    its own socket or blocks the keyboard.
//  * Capabilities come from MESH CAPS at runtime. A tab whose protocol the C5
//    image does not run says so; it never imitates results.
//  * Periodic refresh only while the card is open (5 s status). A running job
//    keeps being polled after the operator returns to the carousel, until done.
//  * Mutations need a locally provisioned key, an explicit confirmation on the
//    device, a fresh MESH CAPS (boot id + counter) and are sent as MESH X.
//  * Every C5 reply to a MESH command, including ones the Lab sent through
//    "C5 MESH ...", updates the same view model.
#include <Preferences.h>
#include "MeshProtocol.h"
#include "MeshDisplay.h"

namespace Console {
namespace MeshUi {
using NH::Mesh::Model;
enum class View : uint8_t { Status, List, Device, Confirm };
static Model model;
static View view = View::Status, returnView = View::Status;
static bool threadTab = false, tabChosen = false;
static uint8_t sel = 0;
// Status view has two pages: primary (state + operational rows, legible at a glance) and
// detail (job history, firmware/boot id, key fingerprint -- secondary, paginated out of the
// primary page instead of shrinking everything to fit). UP/DOWN toggles; independent of tab.
static bool detail = false;
static bool inflight = false; static uint32_t inflightId = 0, observedId = 0;
static char want[124]{}, wantSigned[96]{};
static uint32_t wantSignedAt = 0, confirmAt = 0;
static bool cardOpen = false, confirmFromUsb = false, signedFromUsb = false;
static uint32_t nextStatus = 0, nextCaps = 0, nextPoll = 0;
static char listCmd[48]{}; static uint32_t listPage = 1;
static char jobToken[24]{}; static bool fetchJobPage = false; static uint32_t jobPage = 1;
static char device[8]{};
static char confirmOp[80]{}, confirmText[40]{};
static char notice[44] = "R REFRESH / S SCAN";
// Which stack the current notice is about ('z', 't', or 0 for either): a Zigbee job result is
// not shown on the Thread tab and vice versa.
static char noticeTab = 0;
// Last finished SCAN/ENERGY job per stack, from real C5 job results only.
static NH::Mesh::Display::JobMemory lastJobs;
static uint8_t key[32]; static bool haveKey = false; static char keyFp[9]{};
static uint32_t ctr = 0;

static void say(const char* s) { snprintf(notice, sizeof notice, "%s", s); noticeTab = 0; dirty = true; }
static void sayJob() {  // finished job: one line that fits, tagged with its stack, remembered per stack
  char b[44]; NH::Mesh::Display::jobSummary(model.jobOp, model.jobCode, model.jobRecords, model.jobDetail, b, sizeof b);
  say(b); noticeTab = NH::Mesh::Display::protoOf(model.jobOp);
  lastJobs.record(model.jobOp, model.jobCode, model.jobRecords, model.boot);
}
static bool due(uint32_t now, uint32_t at) { return int32_t(now - at) >= 0; }

static void loadKey() {
  Preferences p; haveKey = false;
  if (p.begin("nh-mesh", true)) { haveKey = p.getBytesLength("key") == 32 && p.getBytes("key", key, 32) == 32; p.end(); }
  if (haveKey) NH::Mesh::fingerprint(key, keyFp); else { memset(key, 0, sizeof key); keyFp[0] = 0; }
}
static bool storeKey(const uint8_t* k) {
  if (!PowerStats::monitor.allow()) return false;
  Preferences p; if (!p.begin("nh-mesh", false)) return false;
  bool ok = k ? p.putBytes("key", k, 32) == 32 : (!p.isKey("key") || p.remove("key"));
  p.end(); if (ok) loadKey(); return ok;
}

// Guards shared with the other radio-adjacent instruments.
static const char* guard() {
  if (fieldBusy() || Survey::running) return "BUSY / FIELD SESSION";
  if (Web::active() || Net::input || Net::joining || Net::pending) return "BUSY / NETWORK SESSION";
  if (!PowerStats::monitor.allow()) return "POWER GUARD";
  if (ESP.getFreeHeap() < 24000) return "HEAP GUARD";
  if (!Net::station || !Net::wasConnected || WiFi.status() != WL_CONNECTED) return "S3 WI-FI REQUIRED";
  return nullptr;
}

static bool issue(const char* cmd, uint32_t now) {
  // A command the allowlist refuses is a local bug, not a C5 or Wi-Fi fault.
  if (!NH::allowedC5(cmd)) { say("REJECTED LOCALLY / NOT SENT"); return false; }
  if (const char* g = guard()) { say(g); return false; }
  if (C5::phase && !C5::automatic) return false;
  if (C5::automatic) C5::yieldHeartbeat();
  if (!C5::start(cmd)) { say(C5::status); model.transportFail(now, C5::status); return false; }
  inflight = true; inflightId = observedId = C5::started; dirty = true;
  return true;
}

static const char* proto() { return threadTab ? "TH" : "ZB"; }

static void startList(const char* cmd, uint32_t page) {
  snprintf(listCmd, sizeof listCmd, "%s", cmd); listPage = page;
  snprintf(want, sizeof want, "%s %lu", cmd, (unsigned long)page);
  sel = 0; view = View::List;
}

static void afterReply(uint32_t now) {
  const char* op = model.lastOp;
  if (model.bootChanged) { jobToken[0] = 0; fetchJobPage = false; lastJobs.clear(); say("C5 RESTARTED / CAPS RENEWED"); nextCaps = now; }
  if (!tabChosen && model.capsSeen && (model.runs("th") || model.runs("zb"))) { threadTab = model.runs("th"); tabChosen = true; }
  if (!model.lastOk) {
    char b[44]; snprintf(b, sizeof b, "%s %.30s", model.lastCode, model.lastDetail); say(b);
    // Another signer moved the counter on: re-read CAPS before the next attempt.
    if (!strcmp(op, "x") && strstr(model.lastDetail, "REPLAY")) { model.capsSeen = false; nextCaps = now; }
    // The C5 no longer knows our job (expired, evicted, or from a previous boot): stop polling it.
    if ((!strcmp(op, "poll") || !strcmp(op, "page") || !strcmp(op, "cancel")) && !strcmp(model.lastCode, "INVALID")) {
      jobToken[0] = 0; fetchJobPage = false; model.forgetJob();
    }
    return;
  }
  if ((!strcmp(op, "start") || !strcmp(op, "x") || !strcmp(op, "poll")) && model.job[0]) {
    snprintf(jobToken, sizeof jobToken, "%s", model.job);
    if (model.jobRunning()) {
      if (strcmp(op, "poll")) say("JOB STARTED / POLLING");
      nextPoll = now + 1200;
    } else if (model.jobPages) {
      fetchJobPage = true; jobPage = 1;
      sayJob();
    } else {
      sayJob();
      nextStatus = now;
    }
  }
  // A USB-confirmed operation's result must stay in C5 RESULT long enough for the Lab to read it.
  if (!strcmp(op, "x") && !model.job[0]) { say("APPLIED / SEE STATUS"); nextStatus = now + (signedFromUsb ? 4000 : 0); }
  if (!strcmp(op, "x")) signedFromUsb = false;
  if (!strcmp(op, "x") && !model.job[0]) { jobToken[0] = 0; fetchJobPage = false; }
  if (!strcmp(op, "page")) { model.page = jobPage; view = View::List; snprintf(listCmd, sizeof listCmd, "JOB"); if (sel >= model.rowCount) sel = 0; nextStatus = now; }
  if (!strcmp(op, "list") && view != View::Device) { view = View::List; if (sel >= model.rowCount) sel = 0; }
}

// Called every loop. `open` is true while the MESH card is on screen.
void tick(uint32_t now, bool open) {
  cardOpen = open;
  if (view == View::Confirm && (!open || due(now, confirmAt + 30000))) {
    view = returnView; confirmFromUsb = false; say(open ? "CONFIRM EXPIRED / NOT SENT" : "CARD CLOSED / NOT SENT");
  }
  // Observe any completed MESH frame, including Lab "C5 MESH ..." traffic.
  if (!C5::phase || C5::automatic) {
    if (C5::started != observedId && !strncmp(C5::last, "MESH ", 5)) {
      observedId = C5::started;
      if (C5::frame.done && !C5::frame.error) { model.apply(C5::frame.text, now, !C5::frame.truncated); afterReply(now); dirty = true; }
    }
  }
  if (inflight) {
    if (C5::started == inflightId && C5::phase && !C5::automatic) return;
    inflight = false;
    if (C5::started != inflightId) { say("SUPERSEDED / RETRYING"); return; }
    observedId = inflightId;
    if (!C5::frame.done || C5::frame.error) { model.transportFail(now, C5::why[0] ? C5::why : C5::status); say(C5::status); nextStatus = now + 5000; dirty = true; return; }
    model.apply(C5::frame.text, now, !C5::frame.truncated);
    afterReply(now); dirty = true;
    return;
  }
  if (C5::phase && !C5::automatic) return;
  char cmd[124];
  if (wantSigned[0]) {
    // A confirmed operation is sent promptly with the card on screen, or not at all.
    if (!open || due(now, wantSignedAt + 15000)) { wantSigned[0] = 0; signedFromUsb = false; say("SIGN EXPIRED / NOT SENT"); return; }
    if (!model.capsFresh(now)) { issue("MESH CAPS", now); return; }
    char mac[17];
    uint32_t next = (ctr > model.c5Ctr ? ctr : model.c5Ctr) + 1;
    if (!haveKey || !NH::Mesh::mac16(key, model.boot, next, wantSigned, mac)) { say("SIGNING FAILED"); wantSigned[0] = 0; return; }
    for (char* p = mac; *p; ++p) if (*p >= 'a' && *p <= 'f') *p = char(*p - 32);
    snprintf(cmd, sizeof cmd, "MESH X %lu %s %s", (unsigned long)next, mac, wantSigned);
    if (issue(cmd, now)) { ctr = next; wantSigned[0] = 0; say("SIGNED REQUEST SENT"); }
    else { wantSigned[0] = 0; signedFromUsb = false; }  // issue() already said why; never retry later
    return;
  }
  if (want[0]) {
    snprintf(cmd, sizeof cmd, "%s", want);
    if (!NH::allowedC5(cmd)) { want[0] = 0; say("REJECTED LOCALLY / NOT SENT"); return; }
    if (issue(cmd, now)) want[0] = 0;
    return;
  }
  if (jobToken[0] && model.jobRunning() && due(now, nextPoll)) {
    nextPoll = now + 1500;
    if (NH::Mesh::jobCommand("POLL", jobToken, 0, cmd, sizeof cmd)) issue(cmd, now); else { jobToken[0] = 0; say("BAD JOB TOKEN"); }
    return;
  }
  if (fetchJobPage && jobToken[0]) {
    if (!NH::Mesh::jobCommand("PAGE", jobToken, jobPage, cmd, sizeof cmd)) { fetchJobPage = false; say("BAD JOB TOKEN"); return; }
    if (issue(cmd, now)) fetchJobPage = false;
    return;
  }
  if (!open) return;
  if ((!model.capsSeen) && due(now, nextCaps)) { nextCaps = now + model.capsRetryMs(); issue("MESH CAPS", now); return; }
  if (model.wantsStatus() && due(now, nextStatus)) { nextStatus = now + 5000; issue("MESH STATUS", now); return; }
}

// ---- operator actions ---------------------------------------------------------
static void requestMutation(const char* op, const char* text) {
  if (!haveKey) { say("NO KEY / USB: ZT KEY SET"); return; }
  if (model.capsSeen && !model.c5Key) { say("C5 HAS NO KEY / USB KEY SET"); return; }
  if (!model.runs(threadTab ? "th" : "zb")) { say("NOT IN THIS C5 IMAGE"); return; }
  if (!NH::Mesh::mutationAllowed(op)) { say("INVALID OPERATION"); return; }
  snprintf(confirmOp, sizeof confirmOp, "%s", op); snprintf(confirmText, sizeof confirmText, "%s", text);
  returnView = view; view = View::Confirm; confirmAt = millis(); confirmFromUsb = false; dirty = true;
}

static void openDevice(const char* shortHex) {
  char dev[12];
  if (!NH::Mesh::shortArg(shortHex, dev, sizeof dev)) { say("BAD DEVICE ADDRESS"); return; }
  snprintf(device, sizeof device, "%s", dev);
  snprintf(want, sizeof want, "MESH ZB DEVICE %s", dev);
  sel = 0; view = View::Device; dirty = true;
}

static const char* selectedEp() {
  unsigned idx = 0;
  for (uint8_t i = 0; i < model.rowCount; ++i) if (!strcmp(model.rows[i].kind, "zb.ep")) { if (idx++ == sel) return model.rows[i].key; }
  return nullptr;
}

static void toUpperShort(const char* in, char* out, size_t cap) {
  char s[8]; NH::Mesh::shortText(in, s, sizeof s); snprintf(out, cap, "0X%s", s);
}

// Returns true if the key was consumed (false lets the deck handle ESC).
bool keys(const Keyboard_Class::KeysState& k, int dx, int dy, bool enter, bool escape) {
  const uint32_t now = millis();
  char c = 0; for (char w : k.word) { if (w >= 'a' && w <= 'z') c = char(w - 32); else if (w >= 'A' && w <= 'Z') c = w; }
  if (view == View::Confirm) {
    if (enter) {
      snprintf(wantSigned, sizeof wantSigned, "%s", confirmOp); wantSignedAt = now; signedFromUsb = confirmFromUsb;
      confirmFromUsb = false; view = returnView; say("SIGNING..."); return true;
    }
    if (escape || k.del) { view = returnView; confirmFromUsb = false; say("CANCELLED / NOTHING SENT"); return true; }
    return true;
  }
  if (escape && wantSigned[0]) { wantSigned[0] = 0; signedFromUsb = false; say("CANCELLED / NOTHING SENT"); return true; }
  if (escape || k.del) {
    if (view == View::Device) { view = View::List; if (listCmd[0] && strcmp(listCmd, "JOB")) startList(listCmd, listPage); return true; }
    if (view == View::List) { view = View::Status; return true; }
    return false;
  }
  if (view == View::Status) {
    if (dx) { threadTab = !threadTab; tabChosen = true; dirty = true; return true; }
    if (dy) { detail = !detail; dirty = true; return true; }
    bool zb = !threadTab;
    // This tab's stack is not in the running C5 image: every action would only be refused.
    if (c && c != 'R' && !model.runs(zb ? "zb" : "th")) {
      say(!model.capsSeen ? "WAITING FOR CAPS / R REFRESH" : zb ? "ZIGBEE NOT IN THIS C5 IMAGE" : "THREAD NOT IN THIS C5 IMAGE");
      return true;
    }
    switch (c) {
      case 'R': nextCaps = nextStatus = now; model.capsSeen = false; say("REFRESHING"); return true;
      case 'S': snprintf(want, sizeof want, "MESH START %s SCAN", proto()); say("SCAN REQUESTED"); return true;
      case 'E': snprintf(want, sizeof want, "MESH START %s ENERGY", proto()); say("ENERGY SCAN REQUESTED"); return true;
      case 'D': startList(zb ? "MESH ZB DEVICES" : "MESH TH NEIGHBORS", 1); return true;
      case 'N': startList(zb ? "MESH ZB NEIGHBORS" : "MESH TH ROUTERS", 1); return true;
      case 'A': startList(zb ? "MESH ZB REPORTS" : "MESH TH ADDRS", 1); return true;
      case 'J': if (jobToken[0] && model.jobPages) { fetchJobPage = true; jobPage = 1; } else say("NO JOB RESULTS"); return true;
      case 'X': if (jobToken[0] && model.jobRunning() && NH::Mesh::jobCommand("CANCEL", jobToken, 0, want, sizeof want)) say("CANCEL REQUESTED"); return true;
      case 'F': requestMutation(zb ? "ZB FORM 15" : "TH FORM 15", zb ? "FORM ZIGBEE PAN ON CH 15?" : "FORM THREAD NET ON CH 15?"); return true;
      case 'L': requestMutation(zb ? "ZB LEAVE" : "TH LEAVE", zb ? "ERASE ZIGBEE NETWORK + REBOOT?" : "LEAVE + ERASE THREAD DATASET?"); return true;
      case 'P': if (zb) requestMutation("ZB PERMIT 60", "OPEN JOINING FOR 60 S?"); return true;
      case 'C': if (zb) requestMutation("ZB CLOSE", "CLOSE JOINING NOW?"); return true;
      case 'K': if (!zb) requestMutation("TH JOIN", "ATTACH WITH STORED DATASET?"); return true;
      default: break;
    }
    return true;
  }
  if (view == View::List) {
    if (dy && model.rowCount) { sel = uint8_t((int(sel) + dy + model.rowCount) % model.rowCount); dirty = true; return true; }
    if (dx && strcmp(listCmd, "JOB")) {
      uint32_t next = dx > 0 ? listPage + 1 : (listPage > 1 ? listPage - 1 : 1);
      if (model.pages && next > model.pages) next = model.pages;
      if (next != listPage) startList(listCmd, next);
      return true;
    }
    if (dx && !strcmp(listCmd, "JOB")) {
      uint32_t next = dx > 0 ? jobPage + 1 : (jobPage > 1 ? jobPage - 1 : 1);
      if (next >= 1 && next <= model.jobPages && next != jobPage) { jobPage = next; fetchJobPage = true; }
      return true;
    }
    if (enter && sel < model.rowCount && !strcmp(model.rows[sel].kind, "zb.dev")) { openDevice(model.rows[sel].key); return true; }
    if (c == 'R' && listCmd[0] && strcmp(listCmd, "JOB")) { startList(listCmd, listPage); return true; }
    return true;
  }
  if (view == View::Device) {
    unsigned eps = 0; for (uint8_t i = 0; i < model.rowCount; ++i) eps += !strcmp(model.rows[i].kind, "zb.ep");
    if (dy && eps) { sel = uint8_t((int(sel) + dy + int(eps)) % int(eps)); dirty = true; return true; }
    char dev[12]; toUpperShort(device, dev, sizeof dev);
    const char* ep = selectedEp();
    char op[80], text[40];
    switch (c) {
      case 'I': snprintf(want, sizeof want, "MESH START ZB INTERVIEW %s", dev); say("INTERVIEW REQUESTED"); return true;
      case 'B': if (!ep) { say("NO ENDPOINT / INTERVIEW FIRST"); return true; }
        snprintf(want, sizeof want, "MESH START ZB READ %s %s 0X0000 0X0004,0X0005,0X0007", dev, ep); say("BASIC READ REQUESTED"); return true;
      case 'S': if (!ep) { say("NO ENDPOINT"); return true; }
        snprintf(want, sizeof want, "MESH START ZB READ %s %s 0X0006 0X0000", dev, ep); say("ON/OFF READ REQUESTED"); return true;
      case 'O': case 'F': case 'T':
        if (!ep) { say("NO ENDPOINT / INTERVIEW FIRST"); return true; }
        snprintf(op, sizeof op, "ZB %s %s %s", c == 'O' ? "ON" : c == 'F' ? "OFF" : "TOGGLE", dev, ep);
        snprintf(text, sizeof text, "%s %s EP%s?", c == 'O' ? "ON" : c == 'F' ? "OFF" : "TOGGLE", dev + 2, ep);
        requestMutation(op, text); return true;
      case 'R': openDevice(device); return true;
      default: return true;
    }
  }
  return true;
}

// ---- drawing --------------------------------------------------------------------
static const char* peerText(NH::Mesh::Peer p) {
  return p == NH::Mesh::Peer::Online ? "ONLINE" : p == NH::Mesh::Peer::Stale ? "STALE" : p == NH::Mesh::Peer::Offline ? "OFFLINE" : "WAITING";
}

void draw() {
  auto& d = M5Cardputer.Display; d.setBrightness(settings.active()); d.fillScreen(BG);
  const uint32_t now = millis(); const auto peer = model.peer(now);
  char b[64];
  const char* right = !model.capsSeen ? "PROFILE ?" : model.runs("zb") ? "ZIGBEE IMAGE" : model.runs("th") ? "THREAD IMAGE" : "WEXP IMAGE";
  plateHeader("ZIGBEE/THREAD", right, peer == NH::Mesh::Peer::Offline && !model.foreign);
  // tabs + peer
  static const char* const tabs[] = {"ZIGBEE", "THREAD"}; static constexpr uint8_t xs[] = {4, 68};
  tabBar(tabs, xs, 2, threadTab ? 1 : 0, NEON);
  const auto st = model.state(now, threadTab ? "th" : "zb");
  using S = NH::Mesh::Model::State;
  const uint16_t stc = st == S::Attached || st == S::Ready ? SIGNAL : st == S::Offline || st == S::Fault ? RED : st == S::Waiting ? MUTED : AMBER;
  // READY is the stack's own report; it is not evidence the radio has done anything.
  // The word itself is drawn large below (critical value); the dot stays here as a quick-glance cue.
  d.fillCircle(230, 24, 4, stc);
  const bool live = model.runs(threadTab ? "th" : "zb");
  using NH::Type::tabY; using NH::Type::COLS; using NH::Type::PITCH;
  if (view == View::Confirm) {
    // Everything that will be signed is shown: both texts wrap instead of being cut.
    unsigned r = 0; tabRow(r++, "CONFIRM AUTHORIZED CHANGE", AMBER);
    r += paragraph(tabY(r), confirmText, 2, IVORY);
    snprintf(b, sizeof b, "OP %s", confirmOp); r += paragraph(tabY(r), b, 5 - r, VIOLET);
    snprintf(b, sizeof b, "KEY %s / SIGNED MESH X", keyFp[0] ? keyFp : "NONE"); tabRow(5, b, MUTED);
    footer("ENTER SEND / ESC CANCEL");
    return;
  }
  if (view == View::List || view == View::Device) {
    if (view == View::Device) snprintf(b, sizeof b, "DEVICE %s / ENDPOINTS", device);
    else if (!strcmp(listCmd, "JOB")) snprintf(b, sizeof b, "%s %lu/%lu (%lu)", model.jobOp, (unsigned long)jobPage, (unsigned long)model.jobPages, (unsigned long)model.jobRecords);
    else snprintf(b, sizeof b, "%s %lu/%lu (%lu)", listCmd + 5, (unsigned long)listPage, (unsigned long)(model.pages ? model.pages : 1), (unsigned long)model.total);
    tabRow(0, b, VIOLET);
    if (inflight) textRight(tabY(0), "...", AMBER);
    // Rows 1-4. The selected record gets a second row when it is wider than the panel, and the list
    // starts late enough to keep it on screen (a page can hold ten records).
    constexpr unsigned LINES = 4;
    auto selectedRow = [&](uint8_t i) { if (view == View::List) return i == sel; unsigned ep = 0; for (uint8_t k = 0; k < i; ++k) ep += !strcmp(model.rows[k].kind, "zb.ep"); return !strcmp(model.rows[i].kind, "zb.ep") && ep == sel; };
    uint8_t at = 0; for (uint8_t i = 0; i < model.rowCount; ++i) if (selectedRow(i)) at = i;
    const unsigned need = model.rowCount && strlen(model.rows[at].text) > COLS ? 2 : 1;
    unsigned start = at + need > LINES ? at + need - LINES : 0, used = 0;
    for (unsigned i = start; i < model.rowCount && used < LINES; ++i) {
      const auto& r = model.rows[i]; const bool on = selectedRow(uint8_t(i)); const int y = tabY(1 + used);
      const unsigned lines = on && used + need <= LINES ? need : 1;
      if (on) for (unsigned k = 0; k < lines; ++k) selectBar(y + int(k) * PITCH);
      const uint16_t c = on ? IVORY : r.kind[0] == 'e' ? RED : i % 2 ? IVORY : SIGNAL;
      if (lines > 1) used += paragraph(y, r.text, 2, c); else { text(LEFT, y, r.text, c); ++used; }
    }
    if (!model.rowCount) tabRow(1, inflight ? L("WAITING FOR C5...") : L("NO RECORDS RETURNED"), MUTED);
    if (view == View::Device) { tabRow(5, "O ON  F OFF  T TOGGLE  ESC", SIGNAL); footer("I INTERVIEW B BASIC S STATE"); }
    else { tabRow(5, notice, MUTED); footer("UP/DOWN / L-R PAGE / ENTER"); }
    return;
  }
  // Notices about the other stack stay on that stack's tab; actions are listed only where they can run.
  const char* shown = noticeTab && noticeTab != (threadTab ? 't' : 'z') ? "R REFRESH / ARROWS SWITCH TAB" : notice;
  using NH::Mesh::Display::HEADLINE_Y; using NH::Mesh::Display::CROW;
  if (detail) {
    // Detail page: job history, firmware/boot id, key fingerprint, and the actions the primary
    // page's single footer line has no room for.
    if (model.capsSeen) {
      const bool ownJob = jobToken[0] && NH::Mesh::Display::protoOf(model.jobOp) == (threadTab ? 't' : 'z');
      uint16_t c4 = MUTED;
      if (live && ownJob && model.jobRunning()) { snprintf(b, sizeof b, "JOB %s RUNNING", model.jobOp); c4 = AMBER; }
      else if (!(live && lastJobs.summary(threadTab, b, sizeof b))) snprintf(b, sizeof b, "GOV %s  HEAP %luK", model.gov[0] ? model.gov : "--", (unsigned long)model.heap / 1024);
      paragraph(tabY(0), b, 2, c4);
      tabRow(2, model.fw, MUTED); snprintf(b, sizeof b, "BOOT %s", model.boot); tabRow(3, b, MUTED);
    } else {
      tabRow(0, "NO JOB DATA YET", MUTED);
      tabRow(2, "NO FW/BOOT YET", MUTED);
    }
    snprintf(b, sizeof b, "KEY %s / C5 KEY %s", haveKey ? keyFp : "NONE", !model.capsSeen ? "?" : model.c5Key ? "SET" : "NONE");
    tabRow(4, b, haveKey && model.c5Key ? SIGNAL : MUTED);
    if (live) tabRow(5, threadTab ? L("N ROUTERS / A ADDRESSES") : L("N NEIGHBORS / A REPORTS"), SIGNAL);
    footer(live ? L("S SCAN / E ENERGY / UP BACK") : model.capsSeen ? L("STACK NOT IN IMAGE / UP BACK") : L("R REFRESH / UP BACK"));
    return;
  }
  // Primary page: the one enlarged critical value (stack/peer state), then up to four rows.
  headline(LEFT, HEADLINE_Y, st == S::Ready ? "READY" : NH::Mesh::Model::stateName(st), stc);
  auto content = [&](unsigned i, const char* s, uint16_t c) { text(LEFT, CROW[i], s, c); };
  if (!model.capsSeen && model.foreign) {
    content(0, L("C5 REACHABLE / NO NH-MESH"), AMBER);
    content(1, model.foreignText, MUTED);
    content(2, L("This C5 image has no mesh:"), MUTED); content(3, L("flash a v8 mesh profile on C5"), MUTED);
  } else if (!model.capsSeen) {
    const bool offline = peer == NH::Mesh::Peer::Offline;
    content(0, offline ? L("C5 NOT REACHABLE") : L("WAITING FOR MESH CAPS"), offline ? RED : AMBER);
    content(1, offline ? model.failText : L("C5 / TCP 2323 / NH-MESH v1"), MUTED);
    content(2, L("v7 images answer UNSUPPORTED:"), MUTED); content(3, L("flash a v8 mesh profile on C5"), MUTED);
  } else if (!live) {
    snprintf(b, sizeof b, "C5 RUNS %s", model.profile); content(0, b, AMBER);
    content(1, threadTab ? L("THREAD NOT IN THIS IMAGE") : L("ZIGBEE NOT IN THIS IMAGE"), IVORY);
    content(2, L("SEPARATE IMAGE: USB REFLASH"), MUTED); content(3, L("DOWN: JOB / FW / KEY"), MUTED);
  } else {
    if (!threadTab) {
      uint16_t c1 = model.zbPermit ? AMBER : IVORY;
      const bool stalled = lastJobs.formStalled(model.zbNet, model.boot);
      if (!strcmp(model.zbNet, "formed")) snprintf(b, sizeof b, "CH %lu / PAN %s", (unsigned long)model.zbCh, model.zbPan);
      else if (stalled) { snprintf(b, sizeof b, "FORM TIMEOUT / STILL FORMING"); c1 = AMBER; }
      else if (!strcmp(model.zbNet, "forming")) { snprintf(b, sizeof b, "FORMING / WAITING FOR STACK"); c1 = AMBER; }
      else snprintf(b, sizeof b, "NO NETWORK / F FORMS CH 15");
      content(0, b, c1);
      if (model.zbPermit) snprintf(b, sizeof b, "DEV %lu / RPT %lu / JOIN %lus", (unsigned long)model.zbDevices, (unsigned long)model.zbReports, (unsigned long)model.zbPermit);
      else snprintf(b, sizeof b, "DEVICES %lu / REPORTS %lu", (unsigned long)model.zbDevices, (unsigned long)model.zbReports);
      content(1, b, c1 == AMBER && model.zbPermit ? AMBER : VIOLET);
    } else {
      const bool attached = !strcmp(model.thRole, "leader") || !strcmp(model.thRole, "router") || !strcmp(model.thRole, "child");
      snprintf(b, sizeof b, "ROLE %s", model.thRole); content(0, b, attached ? SIGNAL : AMBER);
      if (model.thDataset) snprintf(b, sizeof b, "CH %lu PAN %s %s", (unsigned long)model.thCh, model.thPan, model.thName);
      else snprintf(b, sizeof b, "NO DATASET / F FORM / K JOIN");
      content(1, b, IVORY);
    }
    if (paragraph(CROW[2], shown, 2, IVORY) < 2) content(3, L("DOWN: JOB / FW / KEY / MORE"), MUTED);
  }
  if (!live) footer(L("R REFRESH / ARROWS SWITCH TAB"));
  else footer(threadTab ? L("S SCAN / E ENERGY / D NBRS") : L("S SCAN / E ENERGY / D DEVICES"));
}

// ---- CLI4 ------------------------------------------------------------------------
void command(const char* cmd, Reply& out) {
  const uint32_t now = millis();
  if (!strcmp(cmd, "ZT") || !strcmp(cmd, "ZT HELP")) {
    out.add("ZT / Zigbee-Thread client (NH-MESH v1 to the C5)\nZT STATUS: local view + refresh\nUSB only: ZT KEY SET <64 hex>\nZT KEY CLEAR / ZT KEY STATUS\nZT DO <op>: sign + send (needs fresh C5 MESH CAPS)\nC5 MESH CAPS|STATUS|START|POLL|PAGE|CANCEL ... then C5 RESULT\nOps: ZB FORM n|PERMIT s|CLOSE|LEAVE|ON|OFF|TOGGLE short ep\n     ZB REPORT short ep cl attr min max|REMOVE ieee\n     TH FORM n|JOIN|LEAVE\nCard: M then ENTER; R refresh, S scan, F form, P permit\n");
    return;
  }
  if (!strcmp(cmd, "ZT STATUS")) {
    const auto p = model.peer(now);
    out.add("ZT_STATE_ZB=%s ZT_STATE_TH=%s\n", NH::Mesh::Model::stateName(model.state(now, "zb")), NH::Mesh::Model::stateName(model.state(now, "th")));
    out.add("ZT_PEER=%s\nZT_PROFILE=%s\nZT_FW=%s\nZT_BOOT=%s\nZT_PROTO=%s\n", peerText(p), model.capsSeen ? model.profile : "UNKNOWN", model.fw[0] ? model.fw : "UNKNOWN", model.boot[0] ? model.boot : "UNKNOWN", model.capsSeen ? model.proto : "UNKNOWN");
    if (model.zbSeen) out.add("ZB_STACK=%s ZB_NET=%s ZB_CH=%lu ZB_PAN=%s ZB_PERMIT=%lu ZB_DEVICES=%lu\n", model.zbStack, model.zbNet, (unsigned long)model.zbCh, model.zbPan[0] ? model.zbPan : "-", (unsigned long)model.zbPermit, (unsigned long)model.zbDevices);
    if (model.thSeen) out.add("TH_STACK=%s TH_ROLE=%s TH_NAME=%s TH_CH=%lu TH_DATASET=%s\n", model.thStack, model.thRole, model.thName[0] ? model.thName : "-", (unsigned long)model.thCh, model.thDataset ? "YES" : "NO");
    if (jobToken[0]) out.add("JOB=%s OP=%s STATE=%s CODE=%s RECORDS=%lu\n", jobToken, model.jobOp, model.jobState, model.jobCode, (unsigned long)model.jobRecords);
    out.add("LAST=%s %s %s\nKEY=%s C5_KEY=%s\nObservation only; refresh requested.\n", model.lastOp[0] ? model.lastOp : "-", model.lastCode[0] ? model.lastCode : "-", model.lastDetail, haveKey ? keyFp : "NONE", !model.capsSeen ? "UNKNOWN" : model.c5Key ? "SET" : "NONE");
    if (!want[0]) snprintf(want, sizeof want, "%s", model.capsSeen ? "MESH STATUS" : "MESH CAPS");
    return;
  }
  if (!strncmp(cmd, "ZT KEY SET ", 11)) {
    uint8_t k[32];
    if (!NH::Mesh::hexBytes(cmd + 11, k, 32)) { out.add("ERR key must be 64 hex digits\n"); return; }
    bool ok = storeKey(k); memset(k, 0, sizeof k);
    out.add(ok ? "ZT KEY SAVED FINGERPRINT=%s (compare with C5 KEY STATUS)\n" : "ERR key save failed / power guard%s\n", ok ? keyFp : "");
    return;
  }
  if (!strcmp(cmd, "ZT KEY CLEAR")) { out.add(storeKey(nullptr) ? "ZT KEY CLEARED\n" : "ERR clear failed / power guard\n"); return; }
  if (!strcmp(cmd, "ZT KEY STATUS")) { if (haveKey) out.add("ZT_KEY=PRESENT FINGERPRINT=%s\n", keyFp); else out.add("ZT_KEY=ABSENT\n"); return; }
  if (!strncmp(cmd, "ZT DO ", 6)) {
    // USB/CLI requests never sign by themselves: the operation is shown on the
    // open Zigbee/Thread card and only ENTER on the Cardputer signs and sends it.
    const char* op = cmd + 6;
    if (!haveKey) { out.add("ERR no key: USB ZT KEY SET <64 hex>\n"); return; }
    if (!NH::Mesh::mutationAllowed(op)) { out.add("ERR not an allowed mutation (ZT HELP)\n"); return; }
    if (!cardOpen) { out.add("ERR open the ZIGBEE/THREAD card on the Cardputer (M, ENTER), then retry\n"); return; }
    if (view == View::Confirm || wantSigned[0]) { out.add("BUSY another operation awaits confirmation\n"); return; }
    snprintf(confirmOp, sizeof confirmOp, "%s", op);
    snprintf(confirmText, sizeof confirmText, "USB: %.30s?", op);
    returnView = view; view = View::Confirm; confirmAt = now; confirmFromUsb = true; dirty = true;
    out.add("ZT DO PENDING: press ENTER on the Cardputer within 30 s (ESC cancels)\n");
    return;
  }
  out.add("ERR ZT HELP for commands\n");
}

}  // namespace MeshUi
}  // namespace Console
