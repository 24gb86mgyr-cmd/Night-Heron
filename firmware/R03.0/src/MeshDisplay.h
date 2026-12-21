#pragma once
// ZIGBEE/THREAD card: row layout and text helpers, free of Arduino so tests/mesh_display.cpp
// can pin them. MeshDeck.h draws with these.
#include <stdint.h>
#include <stdio.h>
#include <string.h>
namespace NH { namespace Mesh { namespace Display {

// main.cpp ink(): 6x8 font, painted with a background box; from x=8 a line holds
// (240-8)/6 = 38 characters. Text closer than one glyph height overwrites its neighbour.
constexpr int GLYPH_H = 8, LINE_CHARS = 38;

// Status view rows. Every branch uses this one table, so no branch can place text between
// two rows again (the Thread tab once drew at y=66/78 beside rows at 73/85: unreadable).
constexpr int ROW[6] = {37, 49, 61, 73, 85, 97};
constexpr int FOOTER_TOP = 110;  // footer() rule
constexpr bool rowsClear() {
  for (int i = 1; i < 6; ++i) if (ROW[i] - ROW[i - 1] < GLYPH_H + 2) return false;
  return ROW[5] + GLYPH_H < FOOTER_TOP;
}
static_assert(rowsClear(), "MESH status rows overlap each other or the footer");

// 21 Dec legibility pass: status view became two pages instead of shrinking everything to fit.
// HEADLINE_Y is the one enlarged (size-2) critical value -- the stack/peer state word, which used
// to be a size-1 label squeezed into the tab row. CROW are the primary page's normal-size content
// rows: the same information the old R[0..3] held, shifted one slot down to leave room for the
// headline above them. HINT_Y points at the detail page, shown only when a branch leaves room
// (3 of the 4 content rows used). DROW are the detail page's rows -- job history, firmware/boot id,
// key fingerprint. Text there stays size-1 (same LINE_CHARS=38 budget jobSummary() was tuned for --
// doubling it would re-cut the exact strings the Dec 21 fix stopped cutting); the gain is a page
// of their own, spaced wide instead of three of six rows sharing the status view with everything
// else.
constexpr int HEADLINE_Y = 36;
constexpr int CROW[4] = {56, 68, 80, 92};
constexpr int HINT_Y = 100;
constexpr int DROW[3] = {38, 62, 86};
constexpr bool primaryClear() {
  for (int i = 1; i < 4; ++i) if (CROW[i] - CROW[i - 1] < GLYPH_H + 2) return false;
  return HEADLINE_Y + 2 * GLYPH_H <= CROW[0] && CROW[3] + GLYPH_H < FOOTER_TOP && HINT_Y + GLYPH_H < FOOTER_TOP;
}
static_assert(primaryClear(), "MESH primary-page rows overlap the headline or the footer");
constexpr bool detailClear() {
  for (int i = 1; i < 3; ++i) if (DROW[i] - DROW[i - 1] < GLYPH_H + 2) return false;
  return DROW[2] + 2 * GLYPH_H < FOOTER_TOP;
}
static_assert(detailClear(), "MESH detail-page rows overlap each other or the footer");

// Which stack a C5 job op belongs to (op names from firmware/c5 nh_job_begin): 'z' for zb.*,
// 't' for th.*, 0 for anything else.
inline char protoOf(const char* op) {
  if (!op) return 0;
  if (!strncmp(op, "zb.", 3)) return 'z';
  if (!strncmp(op, "th.", 3)) return 't';
  return 0;
}

// "zb.energy" -> "ENERGY", uppercased, at most cap-1 characters.
inline void opLabel(const char* op, char* out, size_t cap) {
  if (!cap) return;
  const char* s = op ? (protoOf(op) ? op + 3 : op) : "";
  size_t n = 0;
  for (; s[n] && n + 1 < cap; ++n) { char c = s[n]; out[n] = (c >= 'a' && c <= 'z') ? char(c - 32) : c; }
  out[n] = 0;
}

// One job result that always fits one card line: "ENERGY TIMEOUT 0 REC / deadline reached; no..."
// The detail is cut to the room left; the whole detail stays in ZT STATUS and the C5 result.
inline void jobSummary(const char* op, const char* code, uint32_t records, const char* detail, char* out, size_t cap) {
  if (!cap) return;
  char label[16]; opLabel(op, label, sizeof label);
  const size_t limit = cap - 1 < size_t(LINE_CHARS) ? cap - 1 : size_t(LINE_CHARS);
  int n = snprintf(out, cap, "%s %s %lu REC", label, code && *code ? code : "?", (unsigned long)records);
  size_t used = n < 0 ? 0 : size_t(n) < limit ? size_t(n) : limit;
  out[used] = 0;
  if (detail && *detail && used + 4 < limit) {
    size_t room = limit - used - 3;
    snprintf(out + used, cap - used, " / %.*s", int(room), detail);
  }
  out[limit] = 0;
}

// Last outcome of each discovery job, recorded only from finished C5 jobs (never inferred from
// stack state), so the card can show what the radio has actually done this session.
struct LastJob { bool seen = false; char code[14]{}; uint32_t records = 0; char boot[9]{}; };
struct JobMemory {
  LastJob zbScan, zbEnergy, thScan, thEnergy, zbForm;
  LastJob* slot(const char* op) {
    if (!op) return nullptr;
    if (!strcmp(op, "zb.form")) return &zbForm;
    if (!strcmp(op, "zb.scan")) return &zbScan;
    if (!strcmp(op, "zb.energy")) return &zbEnergy;
    if (!strcmp(op, "th.scan")) return &thScan;
    if (!strcmp(op, "th.energy")) return &thEnergy;
    return nullptr;
  }
  void record(const char* op, const char* code, uint32_t records, const char* boot = "") {
    LastJob* s = slot(op);
    if (!s || !code || !*code) return;
    s->seen = true; snprintf(s->code, sizeof s->code, "%s", code); s->records = records;
    snprintf(s->boot, sizeof s->boot, "%s", boot ? boot : "");
  }
  // ARGUS rule (21 Dec): zb.state net is "forming", the last zb.form job failed with TIMEOUT, and
  // both belong to the same C5 boot. The stack may still finish later, so this is a warning only:
  // keep polling, never retry automatically, never report the network as formed.
  bool formStalled(const char* net, const char* boot) const {
    return net && !strcmp(net, "forming") && zbForm.seen && !strcmp(zbForm.code, "TIMEOUT") &&
           boot && *boot && !strcmp(zbForm.boot, boot);
  }
  void clear() { *this = JobMemory{}; }
  // "SCAN OK 3 / ENERGY TIMEOUT 0" for one tab; false (out empty) until either has run.
  bool summary(bool thread, char* out, size_t cap) const {
    if (!cap) return false;
    const LastJob& scan = thread ? thScan : zbScan;
    const LastJob& energy = thread ? thEnergy : zbEnergy;
    out[0] = 0;
    if (!scan.seen && !energy.seen) return false;
    char a[32], b[32];  // "ENERGY " + 13-char code + 10-digit count fits
    if (scan.seen) snprintf(a, sizeof a, "SCAN %s %lu", scan.code, (unsigned long)scan.records); else snprintf(a, sizeof a, "SCAN --");
    if (energy.seen) snprintf(b, sizeof b, "ENERGY %s %lu", energy.code, (unsigned long)energy.records); else snprintf(b, sizeof b, "ENERGY --");
    snprintf(out, cap, "%s / %s", a, b);
    if (cap > size_t(LINE_CHARS)) out[LINE_CHARS] = 0;
    return true;
  }
};

}}}  // namespace NH::Mesh::Display
