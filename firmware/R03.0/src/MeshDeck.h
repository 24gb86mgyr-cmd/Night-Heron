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
static bool actionsOpen = false;
static uint8_t actionIndex = 0;
struct MeshAction { char key; const char* label; };
static constexpr MeshAction zbActions[] = {
  {'S',"S  Scan"}, {'E',"E  Energy scan"}, {'D',"D  Devices"}, {'J',"J  Results"},
  {'N',"N  Neighbors"}, {'A',"A  Reports"}, {'R',"R  Refresh"}, {'X',"X  Cancel job"},
  {'P',"P  Open joining"}, {'C',"C  Close joining"}, {'F',"F  Form network"}, {'L',"L  Leave network"}
};
static constexpr MeshAction thActions[] = {
  {'S',"S  Scan"}, {'E',"E  Energy scan"}, {'D',"D  Neighbors"}, {'J',"J  Results"},
  {'N',"N  Routers"}, {'A',"A  Addresses"}, {'R',"R  Refresh"}, {'X',"X  Cancel job"},
  {'K',"K  Join network"}, {'F',"F  Form network"}, {'L',"L  Leave network"}
};
static bool threadTab = false, tabChosen = false;
static uint8_t sel = 0;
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

static void say(const char* s) { snprintf(notice, sizeof notice, "%s", s); noticeTab = 0; dirty = true; if (cardOpen) toast(notice); }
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

static int actionCount() { return threadTab ? int(sizeof thActions / sizeof *thActions) : int(sizeof zbActions / sizeof *zbActions); }
static const MeshAction* actions() { return threadTab ? thActions : zbActions; }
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
  if (!open || view != View::Status) actionsOpen = false;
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
    toast("ENTER SENDS / ESC STOPS"); return true;
  }
  if (view == View::Status && actionsOpen) {
    if (escape || k.del || dx) { actionsOpen = false; dirty = true; return true; }
    if (dy) { actionIndex = uint8_t((actionIndex + actionCount() + dy) % actionCount()); dirty = true; return true; }
    if (enter) c = actions()[actionIndex].key;
    if (!c) return true;
    actionsOpen = false; dirty = true;
    if (!model.capsSeen || model.peer(now) != NH::Mesh::Peer::Online ||
        !model.runs(threadTab ? "th" : "zb")) { say("R TO REFRESH"); return true; }
  }
  if (escape && wantSigned[0]) { wantSigned[0] = 0; signedFromUsb = false; say("CANCELLED / NOTHING SENT"); return true; }
  if (escape || k.del) {
    if (view == View::Device) { view = View::List; if (listCmd[0] && strcmp(listCmd, "JOB")) startList(listCmd, listPage); return true; }
    if (view == View::List) { view = View::Status; return true; }
    return false;
  }
  if (view == View::Status) {
    if (dx) { threadTab = !threadTab; tabChosen = true; dirty = true; return true; }
    if (dy) { cardMove(dy); return true; }
    bool zb = !threadTab;
    if (enter && !c) {
      if (model.capsSeen && model.peer(now) == NH::Mesh::Peer::Online && model.runs(zb ? "zb" : "th")) {
        actionsOpen = true; actionIndex = 0; dirty = true; return true;
      }
      if (!model.capsSeen) { toast("R TO REFRESH"); return true; }
      c = 'R';
    }
    if (c && c != 'R' && model.capsSeen && model.peer(now) != NH::Mesh::Peer::Online) {
      toast("C5 UNKNOWN / R REFRESH"); return true;
    }
    // This tab's stack is not in the running C5 image: every action would only be refused.
    if (c && c != 'R' && !model.runs(zb ? "zb" : "th")) {
      say(!model.capsSeen ? "WAITING FOR THE C5" : zb ? "ZIGBEE NOT IN THIS C5 IMAGE" : "THREAD NOT IN THIS C5 IMAGE");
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
      case 'X': if (jobToken[0] && model.jobRunning() && NH::Mesh::jobCommand("CANCEL", jobToken, 0, want, sizeof want)) say("CANCEL REQUESTED"); else toast("NO JOB IS RUNNING"); return true;
      case 'F': requestMutation(zb ? "ZB FORM 15" : "TH FORM 15", zb ? "FORM ZIGBEE PAN ON CH 15?" : "FORM THREAD NET ON CH 15?"); return true;
      case 'L': requestMutation(zb ? "ZB LEAVE" : "TH LEAVE", zb ? "ERASE ZIGBEE NETWORK + REBOOT?" : "LEAVE + ERASE THREAD DATASET?"); return true;
      case 'P': if (zb) requestMutation("ZB PERMIT 60", "OPEN JOINING FOR 60 S?"); else unused(); return true;
      case 'C': if (zb) requestMutation("ZB CLOSE", "CLOSE JOINING NOW?"); else unused(); return true;
      case 'K': if (!zb) requestMutation("TH JOIN", "ATTACH WITH STORED DATASET?"); else unused(); return true;
      default: unused(); break;
    }
    return true;
  }
  if (view == View::List) {
    if (dy && model.rowCount > 1) { sel = uint8_t((int(sel) + dy + model.rowCount) % model.rowCount); dirty = true; return true; }
    if (dx && strcmp(listCmd, "JOB")) {
      uint32_t next = dx > 0 ? listPage + 1 : (listPage > 1 ? listPage - 1 : 1);
      if (model.pages && next > model.pages) next = model.pages;
      if (next != listPage) startList(listCmd, next); else toast("NO MORE PAGES");
      return true;
    }
    if (dx && !strcmp(listCmd, "JOB")) {
      uint32_t next = dx > 0 ? jobPage + 1 : (jobPage > 1 ? jobPage - 1 : 1);
      if (next >= 1 && next <= model.jobPages && next != jobPage) { jobPage = next; fetchJobPage = true; } else toast("NO MORE PAGES");
      return true;
    }
    if (enter && sel < model.rowCount && !strcmp(model.rows[sel].kind, "zb.dev")) { openDevice(model.rows[sel].key); return true; }
    if (c == 'R' && listCmd[0] && strcmp(listCmd, "JOB")) { startList(listCmd, listPage); return true; }
    if (dy) toast(model.rowCount ? "ONLY ONE ROW" : "NOTHING TO CHOOSE"); else if (enter) toast("NO DETAIL FOR THIS ROW"); else unused();
    return true;
  }
  if (view == View::Device) {
    unsigned eps = 0; for (uint8_t i = 0; i < model.rowCount; ++i) eps += !strcmp(model.rows[i].kind, "zb.ep");
    if (dy && eps > 1) { sel = uint8_t((int(sel) + dy + int(eps)) % int(eps)); dirty = true; return true; }
    char dev[12]; toUpperShort(device, dev, sizeof dev);
    const char* ep = selectedEp();
    char op[80], text[40];
    switch (c) {
      case 'I': snprintf(want, sizeof want, "MESH START ZB INTERVIEW %s", dev); say("INTERVIEW REQUESTED"); return true;
      case 'B': if (!ep) { say("NO ENDPOINT: I FIRST"); return true; }
        snprintf(want, sizeof want, "MESH START ZB READ %s %s 0X0000 0X0004,0X0005,0X0007", dev, ep); say("BASIC READ REQUESTED"); return true;
      case 'S': if (!ep) { say("NO ENDPOINT"); return true; }
        snprintf(want, sizeof want, "MESH START ZB READ %s %s 0X0006 0X0000", dev, ep); say("ON/OFF READ REQUESTED"); return true;
      case 'O': case 'F': case 'T':
        if (!ep) { say("NO ENDPOINT: I FIRST"); return true; }
        snprintf(op, sizeof op, "ZB %s %s %s", c == 'O' ? "ON" : c == 'F' ? "OFF" : "TOGGLE", dev, ep);
        snprintf(text, sizeof text, "%s %s EP%s?", c == 'O' ? "ON" : c == 'F' ? "OFF" : "TOGGLE", dev + 2, ep);
        requestMutation(op, text); return true;
      case 'R': openDevice(device); return true;
      default: if (dy) toast(eps ? "ONLY ONE ENDPOINT" : "NO ENDPOINT: I ASKS"); else unused(); return true;
    }
  }
  return true;
}

// ---- drawing --------------------------------------------------------------------
static const char* peerText(NH::Mesh::Peer p) {
  return p == NH::Mesh::Peer::Online ? "ONLINE" : p == NH::Mesh::Peer::Stale ? "STALE" : p == NH::Mesh::Peer::Offline ? "OFFLINE" : "WAITING";
}

// The job row of the second card: what this stack's radio has actually done since the C5 booted.
static void jobRow(unsigned i, const char* label, const NH::Mesh::Display::LastJob& j) {
  char b[28]; NH::Mesh::Display::JobMemory::brief(j, b, sizeof b);
  paint(i, label, MUTED, b, !j.seen ? MUTED : !strcmp(j.code, "OK") ? SIGNAL : AMBER);
}
void draw() {
  using S = NH::Mesh::Model::State; using P = NH::Mesh::Peer; using NH::Type::ROWS; using NH::Type::COLS;
  const uint32_t now = millis(); const auto peer = model.peer(now); const bool zb = !threadTab, live = model.runs(zb ? "zb" : "th");
  char b[96], c[24];
  if (view == View::Confirm) {
    // Everything that will be signed is on screen: both texts wrap, and a tight fit breaks mid-word
    // rather than dropping characters.
    screen(PG_ZT + 0x10); snprintf(c, sizeof c, "KEY %s", keyFp[0] ? keyFp : "NONE"); header("CONFIRM", c, IVORY, PLATE, AMBER);
    const unsigned n = paragraph(0, confirmText, 2, IVORY); paragraph(n, confirmOp, ROWS - n, VIOLET);
    footer("ENTER", "SIGN+SEND", "ESC", "NO"); done(); return;
  }
  if (view == View::List || view == View::Device) {
    const bool device_ = view == View::Device; screen(PG_ZT + 0x20 + device_);
    const char* title = device_ ? device : !strcmp(listCmd, "JOB") ? model.jobOp : listCmd + 5;
    if (inflight) snprintf(c, sizeof c, "LOADING"); else if (device_) snprintf(c, sizeof c, "DEVICE");
    else if (!strcmp(listCmd, "JOB")) snprintf(c, sizeof c, "%lu/%lu", (unsigned long)jobPage, (unsigned long)model.jobPages);
    else snprintf(c, sizeof c, "%lu/%lu", (unsigned long)listPage, (unsigned long)(model.pages ? model.pages : 1));
    header(title, c);
    // The selected record gets a second row when it is wider than the panel; the list then starts late
    // enough to keep it on screen (a page can hold ten records).
    auto chosen = [&](uint8_t i) { if (!device_) return i == sel; unsigned ep = 0; for (uint8_t k = 0; k < i; ++k) ep += !strcmp(model.rows[k].kind, "zb.ep"); return !strcmp(model.rows[i].kind, "zb.ep") && ep == sel; };
    uint8_t at = 0; for (uint8_t i = 0; i < model.rowCount; ++i) if (chosen(i)) at = i;
    const unsigned need = model.rowCount && strlen(model.rows[at].text) > COLS ? 2 : 1;
    unsigned i = NH::Type::pageOf(at), used = 0; if (at - i + need > ROWS) i = at + need - ROWS;
    for (; i < model.rowCount && used < ROWS; ++i) {
      const auto& r = model.rows[i];
      if (chosen(uint8_t(i))) used += paragraph(used, r.text, need, BG, AMBER);
      else {
        // Too wide for one row: show whole fields and a +, and the full record once it is selected.
        const uint16_t color = r.kind[0] == 'e' ? RED : i % 2 ? IVORY : SIGNAL; const size_t n = strlen(r.text); char part[COLS + 1];
        if (n <= COLS) { paint(used++, r.text, color); continue; }
        const char* eps = strstr(r.text, " EP "); size_t cut = eps && size_t(eps - r.text) < COLS - 1 ? size_t(eps - r.text) : NH::Type::breakAt(r.text, n, COLS - 2);
        while (cut && r.text[cut - 1] == ' ') --cut; memcpy(part, r.text, cut); part[cut] = 0; paint(used++, part, color, "+", AMBER);
      }
    }
    if (!model.rowCount) text(0, inflight ? L("WAITING FOR THE C5") : L("NOTHING RETURNED"), MUTED);
    else pages((model.rowCount + ROWS - 1) / ROWS, at / ROWS);
    if (device_) footer("T", "TOGGLE", "ESC", "BACK"); else if (model.rowCount && !strcmp(model.rows[at].kind, "zb.dev")) footer("ENTER", "OPEN", "ESC", "BACK"); else footer("\1\2", "PAGE", "ESC", "BACK");
    done(); return;
  }
  const auto st = model.state(now, zb ? "zb" : "th");
  const uint16_t sc = st == S::Attached || st == S::Ready ? SIGNAL : st == S::Offline || st == S::Fault ? RED : st == S::Waiting ? MUTED : AMBER;
  const bool current = model.capsSeen && peer == P::Online;
  if (view == View::Status && actionsOpen && current && live) {
    screen(PG_ZT + 0x12); header(zb ? "ZIGBEE" : "THREAD", "ACTIONS");
    const unsigned firstAction = (actionIndex / 4) * 4;
    for (unsigned i = 0; i < 4 && firstAction + i < unsigned(actionCount()); ++i) {
      const char* label = actions()[firstAction+i].label;
      if (firstAction+i == actionIndex) paint(i, label, BG, "", 0, AMBER);
      else paint(i, label, IVORY);
    }
    pages((actionCount()+3)/4, firstAction/4);
    footer("ENTER", "SELECT", "ESC", "BACK"); done(); return;
  }
  if (view == View::Status && actionsOpen) actionsOpen = false;
  screen(PG_ZT + threadTab); tabs("ZIGBEE", "THREAD", threadTab, sc);
  // READY is the stack's own report; it is not evidence the radio has done anything. Jobs are next door.
  if (card()) {
    hero(model.capsSeen && !current ? "REFRESH" : model.capsSeen && !live ? "INACTIVE" : NH::Mesh::Model::stateName(st), sc);
    if (!model.capsSeen && model.foreign) { text(0, "C5 HAS NO MESH IMAGE", AMBER); text(1, "It answers, but needs", MUTED); text(2, "a v8 mesh image.", MUTED); }
    else if (!model.capsSeen && peer == P::Offline) { text(0, "C5 NOT REACHABLE", RED); paragraph(1, model.failText, 2, MUTED); }
    else if (!model.capsSeen) { text(0, "WAITING FOR THE C5", AMBER); text(1, "TCP 2323 / NH-MESH v1", MUTED); text(2, "Needs a v8 mesh image", MUTED); }
    else if (!current) { text(0, peer == P::Offline ? "C5 NOT REACHABLE" : "C5 STATUS STALE", AMBER); text(1, "Image unknown", MUTED); }
    else if (!live) {
      snprintf(b, sizeof b, "C5 RUNS %.12s", model.profile); text(0, b, AMBER);
      text(1, zb ? "Zigbee needs USB flash" : "Thread needs USB flash");
      text(2, "Left/right changes tab", MUTED);
    }
    else if (zb) {
      if (!strcmp(model.zbNet, "formed")) { snprintf(b, sizeof b, "CH %lu", (unsigned long)model.zbCh); snprintf(c, sizeof c, "PAN %s", model.zbPan); paint(0, b, IVORY, c, IVORY); }
      else if (lastJobs.formStalled(model.zbNet, model.boot)) text(0, "FORM TIMED OUT, WAITING", AMBER);
      else if (!strcmp(model.zbNet, "forming")) text(0, "FORMING A NETWORK", AMBER);
      else text(0, "NO NETWORK YET", MUTED);
      snprintf(b, sizeof b, "%lu DEVICES", (unsigned long)model.zbDevices); char n[12]; snprintf(c, sizeof c, "%s REPORTS", compact(model.zbReports, n, sizeof n)); paint(1, b, IVORY, c, IVORY);
      if (model.zbPermit) { snprintf(c, sizeof c, "%lus", (unsigned long)model.zbPermit); bar(2, L("JOINING IS OPEN"), c); } else text(2, strcmp(model.zbNet, "formed") ? L("F FORMS ONE ON CH 15") : L("P OPENS JOINING"), MUTED);
    } else {
      const bool attached = st == S::Attached; fact(0, "Role", model.thRole[0] ? model.thRole : "--", attached ? SIGNAL : AMBER);
      if (model.thDataset) { snprintf(b, sizeof b, "CH %lu", (unsigned long)model.thCh); snprintf(c, sizeof c, "PAN %s", model.thPan); paint(1, b, IVORY, c, IVORY); text(2, model.thName, VIOLET); }
      else { text(1, "NO NETWORK DATASET", MUTED); text(2, "F FORMS / K JOINS", MUTED); }
    }
  }
  if (model.capsSeen && card()) {
    const bool own = jobToken[0] && NH::Mesh::Display::protoOf(model.jobOp) == (zb ? 'z' : 't');
    if (live && own && model.jobRunning()) { char op[16]; NH::Mesh::Display::opLabel(model.jobOp, op, sizeof op); bar(0, L("RUNNING"), op); jobRow(1, "Last energy", zb ? lastJobs.zbEnergy : lastJobs.thEnergy); }
    else { jobRow(0, "Last scan", zb ? lastJobs.zbScan : lastJobs.thScan); jobRow(1, "Last energy", zb ? lastJobs.zbEnergy : lastJobs.thEnergy); }
    fact(2, "Governor", model.gov[0] ? model.gov : "--"); snprintf(b, sizeof b, "%luK", (unsigned long)model.heap / 1024); fact(3, "C5 heap", b);
  }
  if (model.capsSeen && card()) { text(0, "C5 FIRMWARE", MUTED); paragraph(1, model.fw, 2, VIOLET); fact(3, "Boot id", model.boot); }
  if (model.foreign && card()) { text(0, "THE C5 ANSWERED:", MUTED); paragraph(1, model.foreignText, 2, VIOLET); }
  if (card()) {
    fact(0, "Link", peerText(peer), peer == P::Online ? SIGNAL : AMBER); fact(1, "Local key", haveKey ? keyFp : "NONE", haveKey ? SIGNAL : MUTED);
    fact(2, "C5 key", !model.capsSeen ? "?" : model.c5Key ? "SET" : "NONE", model.c5Key ? SIGNAL : MUTED); if (!haveKey) text(3, "USB: ZT KEY SET <hex>", MUTED);
  }
  if (!live || !current) footer("R", "REFRESH", "\1\2", "TAB");
  else footer("ENTER", "ACTIONS", "\1\2", "TAB");
  done();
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
    if (!cardOpen) { out.add("ERR open the ZIGBEE/THREAD card on the Cardputer (key 9), then retry\n"); return; }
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
