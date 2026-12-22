#pragma once
// ZIGBEE/THREAD card: row layout and text helpers, free of Arduino so tests/mesh_display.cpp
// can pin them. MeshDeck.h draws with these.
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "PanelText.h"
namespace NH { namespace Mesh { namespace Display {

// The card draws on the shared grid in PanelText.h: a tab bar, then six 14 px rows of 29 columns.
// The primary page spends the first row and a bit on one enlarged state word (HEADLINE_Y) and has
// four content rows (CROW) under it. The detail page and the lists use all six rows (NH::Type::tabY).
using NH::Type::COLS;
constexpr size_t SUMMARY_CHARS = 2 * COLS;  // job text may wrap once
constexpr int HEADLINE_Y = 35, HEADLINE_H = 16;
constexpr int CROW[4] = {51, 65, 79, 93};
constexpr bool primaryClear() {
  for (int i = 1; i < 4; ++i) if (CROW[i] - CROW[i - 1] < NH::Type::PITCH) return false;
  return HEADLINE_Y > NH::Type::TAB_RULE && HEADLINE_Y + HEADLINE_H <= CROW[0] + NH::Type::CAP_TOP && CROW[3] + NH::Type::INK_BOTTOM < NH::Type::FOOT_RULE;
}
static_assert(primaryClear(), "MESH primary-page rows overlap the headline or the footer");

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

// One job result in at most limit characters: "ENERGY TIMEOUT 0 REC / deadline reached; no...".
// The outcome comes first, so a one-row notice keeps it and only loses the detail; the whole detail
// stays in ZT STATUS and the C5 result.
inline void jobSummary(const char* op, const char* code, uint32_t records, const char* detail, char* out, size_t cap, size_t width = COLS) {
  if (!cap) return;
  char label[16]; opLabel(op, label, sizeof label);
  const size_t limit = cap - 1 < width ? cap - 1 : width;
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
  // "SCAN OK 3 / ENERGY TIMEOUT 0" for one tab, up to two rows; false (out empty) until either has run.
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
    if (cap > SUMMARY_CHARS) out[SUMMARY_CHARS] = 0;
    return true;
  }
};

}}}  // namespace NH::Mesh::Display
