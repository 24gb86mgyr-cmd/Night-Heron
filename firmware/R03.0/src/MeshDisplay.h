#pragma once
// ZIGBEE/THREAD card: text helpers, free of Arduino so tests/mesh_display.cpp
// can pin them. MeshDeck.h draws with these.
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "PanelText.h"
namespace NH { namespace Mesh { namespace Display {

// Rows, columns and type sizes are the shared ones in PanelText.h.
using NH::Type::COLS;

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
  // "OK 3" or "NOT RUN": the last outcome of one job, for its own labelled row.
  static void brief(const LastJob& j, char* out, size_t cap) {
    if (j.seen) snprintf(out, cap, "%s %lu", j.code, (unsigned long)j.records); else snprintf(out, cap, "NOT RUN");
  }
};

}}}  // namespace NH::Mesh::Display
