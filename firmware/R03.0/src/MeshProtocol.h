#pragma once
// NH-MESH v1 client core for PHOSPHOR (portable C++, no Arduino dependency so
// tests/mesh_model.cpp exercises exactly this code on the host).
//
//  * commandAllowed(): the S3 forwards only the documented MESH grammar to
//    the C5 (strict tokens, uppercase canonical form, bounded length).
//  * Model::apply(): parses a completed frame body (flat JSON records, one
//    per line) into a typed view model. Nothing is inferred: fields the C5 did
//    not send stay empty, and a frame without a valid header is rejected.
//  * Signer: HMAC-SHA256 request signing for authenticated mutations
//    ("MESH X <ctr> <mac16> <op>"), identical to the C5 and host tools
//    (shared vectors in tests).
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

namespace NH {
namespace Mesh {

// ---- SHA-256 / HMAC ---------------------------------------------------------
struct Sha256 {
  uint32_t h[8];
  uint64_t bits = 0;
  uint8_t block[64];
  size_t used = 0;
  static uint32_t ror(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }
  Sha256() {
    static const uint32_t iv[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
                                   0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    memcpy(h, iv, sizeof h);
  }
  void compress(const uint8_t* p) {
    static const uint32_t K[64] = {
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
        0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
        0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
        0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
        0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
        0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
        0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
        0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
    uint32_t w[64];
    for (int i = 0; i < 16; ++i)
      w[i] = uint32_t(p[4 * i]) << 24 | uint32_t(p[4 * i + 1]) << 16 | uint32_t(p[4 * i + 2]) << 8 | p[4 * i + 3];
    for (int i = 16; i < 64; ++i) {
      uint32_t s0 = ror(w[i - 15], 7) ^ ror(w[i - 15], 18) ^ (w[i - 15] >> 3);
      uint32_t s1 = ror(w[i - 2], 17) ^ ror(w[i - 2], 19) ^ (w[i - 2] >> 10);
      w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], k = h[7];
    for (int i = 0; i < 64; ++i) {
      uint32_t t1 = k + (ror(e, 6) ^ ror(e, 11) ^ ror(e, 25)) + ((e & f) ^ (~e & g)) + K[i] + w[i];
      uint32_t t2 = (ror(a, 2) ^ ror(a, 13) ^ ror(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
      k = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
    }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += k;
  }
  void update(const void* data, size_t n) {
    const uint8_t* p = static_cast<const uint8_t*>(data);
    bits += uint64_t(n) * 8;
    while (n) {
      size_t take = 64 - used < n ? 64 - used : n;
      memcpy(block + used, p, take);
      used += take; p += take; n -= take;
      if (used == 64) { compress(block); used = 0; }
    }
  }
  void final(uint8_t out[32]) {
    uint64_t total = bits;
    uint8_t pad = 0x80, zero = 0;
    update(&pad, 1);
    while (used != 56) update(&zero, 1);
    uint8_t len[8];
    for (int i = 0; i < 8; ++i) len[i] = uint8_t(total >> (56 - 8 * i));
    update(len, 8);
    for (int i = 0; i < 8; ++i) {
      out[4 * i] = uint8_t(h[i] >> 24); out[4 * i + 1] = uint8_t(h[i] >> 16);
      out[4 * i + 2] = uint8_t(h[i] >> 8); out[4 * i + 3] = uint8_t(h[i]);
    }
  }
};

inline void hmacSha256(const uint8_t* key, size_t keyLen, const void* msg, size_t msgLen, uint8_t out[32]) {
  uint8_t k[64] = {0}, pad[64], inner[32];
  if (keyLen > 64) { Sha256 s; s.update(key, keyLen); s.final(k); } else memcpy(k, key, keyLen);
  for (int i = 0; i < 64; ++i) pad[i] = k[i] ^ 0x36;
  { Sha256 s; s.update(pad, 64); s.update(msg, msgLen); s.final(inner); }
  for (int i = 0; i < 64; ++i) pad[i] = k[i] ^ 0x5c;
  { Sha256 s; s.update(pad, 64); s.update(inner, 32); s.final(out); }
  volatile uint8_t* z = k; for (size_t i = 0; i < sizeof k; ++i) z[i] = 0;
}

inline int hexDigit(char c) {
  return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

inline bool hexBytes(const char* hex, uint8_t* out, size_t n) {
  if (!hex || strlen(hex) != n * 2) return false;
  for (size_t i = 0; i < n; ++i) {
    int a = hexDigit(hex[2 * i]), b = hexDigit(hex[2 * i + 1]);
    if (a < 0 || b < 0) return false;
    out[i] = uint8_t(a << 4 | b);
  }
  return true;
}

// Canonical operation: uppercase, single spaces, trimmed. Returns false if it
// contains anything outside printable ASCII or does not fit.
inline bool canonical(const char* in, char* out, size_t cap) {
  size_t n = 0; bool space = true;
  for (; *in; ++in) {
    unsigned char c = (unsigned char)*in;
    if (c < 32 || c > 126) return false;
    if (c == ' ') { if (!space) { if (n + 1 >= cap) return false; out[n++] = ' '; } space = true; continue; }
    if (n + 1 >= cap) return false;
    out[n++] = (c >= 'a' && c <= 'z') ? char(c - 32) : char(c);
    space = false;
  }
  if (n && out[n - 1] == ' ') --n;
  out[n] = 0;
  return n > 0;
}

// mac16 over "NHM1|<boot8 lowercase>|<ctr>|<canonical op>".
inline bool mac16(const uint8_t key[32], const char* boot8, uint32_t ctr, const char* op, char out[17]) {
  if (!boot8 || strlen(boot8) != 8) return false;
  char b[9];
  for (int i = 0; i < 8; ++i) { if (hexDigit(boot8[i]) < 0) return false; b[i] = (boot8[i] >= 'A' && boot8[i] <= 'F') ? char(boot8[i] + 32) : boot8[i]; }
  b[8] = 0;
  char msg[180];
  int n = snprintf(msg, sizeof msg, "NHM1|%s|%lu|%s", b, (unsigned long)ctr, op);
  if (n <= 0 || n >= int(sizeof msg)) return false;
  uint8_t mac[32];
  hmacSha256(key, 32, msg, size_t(n), mac);
  for (int i = 0; i < 8; ++i) snprintf(out + 2 * i, 3, "%02x", mac[i]);
  out[16] = 0;
  return true;
}

inline void fingerprint(const uint8_t key[32], char out[9]) {
  Sha256 s; s.update("NHK1", 4); s.update(key, 32);
  uint8_t d[32]; s.final(d);
  for (int i = 0; i < 4; ++i) snprintf(out + 2 * i, 3, "%02x", d[i]);
  out[8] = 0;
}

// ---- forwarding allowlist ---------------------------------------------------
inline bool tokenIs(const char* t, const char* const* list, size_t n) {
  for (size_t i = 0; i < n; ++i) if (!strcmp(t, list[i])) return true;
  return false;
}
inline bool isDec(const char* t, size_t maxLen) {
  size_t n = strlen(t); if (!n || n > maxLen) return false;
  for (; *t; ++t) if (*t < '0' || *t > '9') return false;
  return true;
}
inline bool isHexTok(const char* t, size_t minLen, size_t maxLen, bool allow0x) {
  if (allow0x && t[0] == '0' && t[1] == 'X') t += 2;
  size_t n = strlen(t); if (n < minLen || n > maxLen) return false;
  for (; *t; ++t) if (hexDigit(*t) < 0 || (*t >= 'a' && *t <= 'f')) return false;
  return true;
}
inline bool isShort(const char* t) { return isHexTok(t, 1, 4, true); }
inline bool isHexList(const char* t) {  // "0000,0004" (uppercase), 1..8 entries
  int count = 0; const char* p = t;
  while (*p) {
    char tok[8]; size_t n = strcspn(p, ",");
    if (!n || n >= sizeof tok || ++count > 8) return false;
    memcpy(tok, p, n); tok[n] = 0;
    if (!isShort(tok)) return false;
    p += n; if (*p == ',') { ++p; if (!*p) return false; }
  }
  return count > 0;
}
inline bool isIp6(const char* t) {
  size_t n = strlen(t); if (n < 2 || n > 45) return false;
  int colons = 0;
  for (; *t; ++t) { if (*t == ':') ++colons; else if (hexDigit(*t) < 0 || (*t >= 'a' && *t <= 'f')) return false; }
  return colons >= 2;
}
inline bool isToken(const char* t) {  // "9F3A12BC-12"
  if (strlen(t) < 10 || strlen(t) > 19 || t[8] != '-') return false;
  for (int i = 0; i < 8; ++i) if (hexDigit(t[i]) < 0 || (t[i] >= 'a' && t[i] <= 'f')) return false;
  return isDec(t + 9, 10);
}

// argv form of a canonical command; returns argc (0 if too many tokens)
inline int split(char* s, char** argv, int max) {
  int argc = 0; char* p = s;
  while (*p) { if (argc == max) return 0; argv[argc++] = p; char* sp = strchr(p, ' '); if (!sp) break; *sp = 0; p = sp + 1; }
  return argc;
}

// Read-only radio jobs: "ZB SCAN" ... (argv starts at the protocol token)
inline bool startOpAllowed(int argc, char** a) {
  if (argc < 2) return false;
  bool zb = !strcmp(a[0], "ZB"), th = !strcmp(a[0], "TH");
  if (!zb && !th) return false;
  if ((!strcmp(a[1], "SCAN") || !strcmp(a[1], "ENERGY")) && argc == 2) return true;
  if (zb && (!strcmp(a[1], "INTERVIEW") || !strcmp(a[1], "NBR")) && argc == 3) return isShort(a[2]);
  if (zb && !strcmp(a[1], "READ") && argc == 6) return isShort(a[2]) && isDec(a[3], 3) && isShort(a[4]) && isHexList(a[5]);
  if (th && !strcmp(a[1], "PING") && (argc == 3 || argc == 4)) return isIp6(a[2]) && (argc == 3 || isDec(a[3], 2));
  if (th && !strcmp(a[1], "SERVICE") && argc == 3) return isIp6(a[2]);
  return false;
}

// Mutations (only ever sent inside MESH X, signed)
inline bool mutationAllowed(int argc, char** a) {
  if (argc < 2) return false;
  bool zb = !strcmp(a[0], "ZB"), th = !strcmp(a[0], "TH");
  if (zb) {
    if (!strcmp(a[1], "FORM") && argc == 3) return isDec(a[2], 2);
    if (!strcmp(a[1], "PERMIT") && argc == 3) return isDec(a[2], 3);
    if ((!strcmp(a[1], "CLOSE") || !strcmp(a[1], "LEAVE")) && argc == 2) return true;
    if ((!strcmp(a[1], "ON") || !strcmp(a[1], "OFF") || !strcmp(a[1], "TOGGLE")) && argc == 4) return isShort(a[2]) && isDec(a[3], 3);
    if (!strcmp(a[1], "REPORT") && argc == 8)
      return isShort(a[2]) && isDec(a[3], 3) && isShort(a[4]) && isShort(a[5]) && isDec(a[6], 4) && isDec(a[7], 5);
    if (!strcmp(a[1], "REMOVE") && argc == 3) return isHexTok(a[2], 16, 16, true);
  }
  if (th) {
    if (!strcmp(a[1], "FORM") && argc == 3) return isDec(a[2], 2);
    if ((!strcmp(a[1], "JOIN") || !strcmp(a[1], "LEAVE")) && argc == 2) return true;
  }
  return false;
}

inline bool mutationAllowed(const char* op) {
  char buf[120], canon[120];
  if (!canonical(op, canon, sizeof canon) || strcmp(op, canon)) return false;
  memcpy(buf, canon, sizeof buf);
  char* a[12]; int n = split(buf, a, 12);
  return n && mutationAllowed(n, a);
}

// Full MESH grammar accepted for forwarding to the C5 (command must already be
// canonical, i.e. what NH::normalize produces).
inline bool commandAllowed(const char* cmd) {
  if (!cmd || strncmp(cmd, "MESH ", 5) || strlen(cmd) > 115) return false;
  char buf[120], canon[120];
  if (!canonical(cmd, canon, sizeof canon) || strcmp(cmd, canon)) return false;
  memcpy(buf, cmd, strlen(cmd) + 1);
  char* a[14]; int n = split(buf, a, 14);
  if (n < 2) return false;
  const char* v = a[1];
  if ((!strcmp(v, "CAPS") || !strcmp(v, "STATUS")) && n == 2) return true;
  if (!strcmp(v, "START")) return startOpAllowed(n - 2, a + 2);
  if (!strcmp(v, "POLL") || !strcmp(v, "CANCEL")) return n == 3 && isToken(a[2]);
  if (!strcmp(v, "PAGE")) return n == 4 && isToken(a[2]) && isDec(a[3], 3);
  if (!strcmp(v, "ZB") && n >= 3 && n <= 4) {
    static const char* const t[] = {"DEVICES", "NEIGHBORS", "REPORTS"};
    if (tokenIs(a[2], t, 3)) return n == 3 || isDec(a[3], 2);
    return !strcmp(a[2], "DEVICE") && n == 4 && isShort(a[3]);
  }
  if (!strcmp(v, "TH") && n >= 3 && n <= 4) {
    static const char* const t[] = {"NEIGHBORS", "ROUTERS", "ADDRS", "BR"};
    return tokenIs(a[2], t, 4) && (n == 3 || isDec(a[3], 2));
  }
  if (!strcmp(v, "X") && n >= 6) return isDec(a[2], 10) && isHexTok(a[3], 16, 16, false) && mutationAllowed(n - 4, a + 4);
  return false;
}

// ---- flat JSON field extraction ---------------------------------------------
// Finds "key": in a flat object and copies the value (string unescaped, or the
// bare token for numbers/booleans/null). Returns false if absent or malformed.
inline bool field(const char* line, const char* key, char* out, size_t cap) {
  if (!line || !key || !cap || line[0] != '{') return false;
  size_t klen = strlen(key);
  const char* p = line + 1;
  while (*p) {
    if (*p != '"') return false;
    const char* k = ++p;
    while (*p && *p != '"') { if (*p == '\\') return false; ++p; }
    if (*p != '"') return false;
    bool match = size_t(p - k) == klen && !strncmp(k, key, klen);
    ++p;
    if (*p++ != ':') return false;
    size_t n = 0;
    if (*p == '"') {
      ++p;
      while (*p && *p != '"') {
        char c = *p++;
        if (c == '\\') {
          char e = *p++;
          if (e == 'u') {
            int v = 0;
            for (int i = 0; i < 4; ++i) { int d = hexDigit(*p++); if (d < 0) return false; v = v * 16 + d; }
            // '<' '>' stay escaped as '.' so radio-supplied text can never form "NH> "
            c = (v >= 32 && v <= 126 && v != '<' && v != '>') ? char(v) : '.';
          } else if (e == '"' || e == '\\' || e == '/') c = e;
          else if (!e) return false;
          else c = '.';
        }
        if (match && n + 1 < cap) out[n++] = c;
      }
      if (*p++ != '"') return false;
    } else {
      while (*p && *p != ',' && *p != '}') { if (match && n + 1 < cap) out[n++] = *p; ++p; }
    }
    if (match) { out[n] = 0; return true; }
    if (*p == ',') { ++p; continue; }
    return false;
  }
  return false;
}
inline bool fieldU32(const char* line, const char* key, uint32_t& v) {
  char t[16]; if (!field(line, key, t, sizeof t) || !isDec(t, 10)) return false;
  unsigned long long x = 0; for (const char* p = t; *p; ++p) x = x * 10 + unsigned(*p - '0');
  if (x > 0xffffffffull) return false;
  v = uint32_t(x);
  return true;
}
inline bool fieldInt(const char* line, const char* key, int32_t& v) {
  char t[16]; if (!field(line, key, t, sizeof t)) return false;
  const char* p = t; bool neg = *p == '-'; if (neg) ++p;
  if (!isDec(p, 9)) return false;
  long x = 0; for (; *p; ++p) x = x * 10 + (*p - '0');
  v = int32_t(neg ? -x : x); return true;
}
inline bool fieldBool(const char* line, const char* key, bool& v) {
  char t[8]; if (!field(line, key, t, sizeof t)) return false;
  if (!strcmp(t, "true")) { v = true; return true; }
  if (!strcmp(t, "false")) { v = false; return true; }
  return false;
}
template <size_t N> inline void copyField(const char* line, const char* key, char (&dst)[N]) {
  if (!field(line, key, dst, N)) dst[0] = 0;
}

// "0x1a2b" -> "1A2B"
inline void shortText(const char* in, char* out, size_t cap) {
  const char* p = (in[0] == '0' && (in[1] == 'x' || in[1] == 'X')) ? in + 2 : in;
  size_t n = 0;
  for (; *p && n + 1 < cap; ++p) out[n++] = (*p >= 'a' && *p <= 'f') ? char(*p - 32) : *p;
  out[n] = 0;
}

// ---- commands built from C5-supplied identifiers ------------------------------
// The C5 reports job tokens and addresses in lowercase ("9f3a12bc-4", "0x1a2b");
// the allowlist and C5::start accept only the canonical uppercase form. Every
// command the card derives from a record goes through these, which return false
// (and leave nothing usable in out) unless the result passes commandAllowed().
inline bool jobCommand(const char* verb, const char* job, uint32_t page, char* out, size_t cap) {
  char t[24]; size_t n = strlen(job);
  if (!cap || n >= sizeof t) { if (cap) out[0] = 0; return false; }
  for (size_t i = 0; i <= n; ++i) t[i] = (job[i] >= 'a' && job[i] <= 'z') ? char(job[i] - 32) : job[i];
  int w = page ? snprintf(out, cap, "MESH %s %s %lu", verb, t, (unsigned long)page) : snprintf(out, cap, "MESH %s %s", verb, t);
  if (w <= 0 || size_t(w) >= cap || !commandAllowed(out)) { out[0] = 0; return false; }
  return true;
}
// "0x1a2b" / "1A2B" -> "0X1A2B"
inline bool shortArg(const char* raw, char* out, size_t cap) {
  char s[8]; shortText(raw, s, sizeof s);
  int w = snprintf(out, cap, "0X%s", s);
  if (w <= 0 || size_t(w) >= cap || !isShort(out)) { if (cap) out[0] = 0; return false; }
  return true;
}

// ---- view model --------------------------------------------------------------
enum class Peer : uint8_t { Waiting, Online, Stale, Offline };

struct Row {
  char text[40];
  char key[24];   // selection payload (e.g. short address or IEEE)
  char kind[12];  // record type
};

struct Model {
  static constexpr uint32_t FRESH_MS = 30000;
  // identity / capabilities (MESH CAPS)
  bool capsSeen = false; uint32_t capsAt = 0;
  char boot[9]{}, fw[40]{}, profile[8]{}, proto[4]{}, features[200]{};
  bool c5Key = false; uint32_t c5Ctr = 0;
  // last header
  bool lastOk = false; uint32_t lastAt = 0, seq = 0;
  char lastOp[10]{}, lastCode[14]{}, lastDetail[64]{};
  bool bootChanged = false;
  // transport
  uint32_t failAt = 0, okAt = 0; char failText[32]{};
  // A complete frame arrived but its body is not NH-MESH (legacy or narrower C5 image). Framed TCP works and
  // the C5 is reachable, so this is reported as UNSUPPORTED, never as a transport failure.
  bool foreign = false; char foreignText[32]{};
  // MESH STATUS
  bool statusSeen = false; uint32_t statusAt = 0;
  char gov[10]{}, owner[10]{}, runJob[24]{}, fault[48]{};
  uint32_t heap = 0, heapMin = 0;
  bool wifiUp = false; int32_t wifiRssi = 0;
  // Zigbee state
  bool zbSeen = false; char zbStack[8]{}, zbNet[10]{}, zbPan[8]{}, zbNote[48]{};
  uint32_t zbCh = 0, zbPermit = 0, zbDevices = 0, zbReports = 0;
  // Thread state
  bool thSeen = false; char thStack[8]{}, thRole[10]{}, thName[18]{}, thPan[8]{}, thRloc[8]{}, thNote[48]{};
  uint32_t thCh = 0; bool thDataset = false;
  // job
  char job[24]{}, jobOp[16]{}, jobState[10]{}, jobCode[14]{}, jobDetail[48]{};
  uint32_t jobRecords = 0, jobPages = 0; bool jobMut = false;
  // rows of the last page/list/detail
  Row rows[10]{}; uint8_t rowCount = 0;
  uint32_t page = 0, pages = 0, total = 0;
  char listTitle[24]{};

  bool hasFeature(const char* f) const {
    size_t n = strlen(f); const char* p = features;
    while ((p = strstr(p, f))) { if ((p == features || p[-1] == ' ') && (p[n] == 0 || p[n] == ' ')) return true; p += n; }
    return false;
  }
  bool runs(const char* protoName) const { return capsSeen && !strcmp(proto, protoName); }
  Peer peer(uint32_t now) const {
    if (!okAt && !failAt) return Peer::Waiting;
    if (failAt && (!okAt || int32_t(failAt - okAt) > 0)) return Peer::Offline;
    return uint32_t(now - okAt) <= FRESH_MS ? Peer::Online : Peer::Stale;
  }
  bool capsFresh(uint32_t now) const { return capsSeen && uint32_t(now - capsAt) <= 60000; }
  // One explicit state per tab ("zb"/"th") for the card badge (NH-MESH-01 §09:
  // offline, unsupported, scanning, attached, busy, fault and stale shown separately).
  enum class State : uint8_t { Offline, Waiting, Stale, Unsupported, Fault, Scanning, Busy, Attached, Ready };
  State state(uint32_t now, const char* tab) const {
    const Peer p = peer(now);
    if (p == Peer::Offline) return foreign ? State::Unsupported : State::Offline;
    if (p == Peer::Waiting || !capsSeen) return State::Waiting;
    if (p == Peer::Stale) return State::Stale;
    if (!runs(tab)) return State::Unsupported;
    const bool zb = !strcmp(tab, "zb");
    if (!strcmp(gov, "FAULT") || !strcmp(gov, "RECOVERY") || !strcmp(zb ? zbStack : thStack, "fault")) return State::Fault;
    // Field contract §10/§11: stack is one of init/ready/fault. Before any zb.state/th.state has
    // arrived at all (stack==""), Ready is the deliberate default -- CAPS alone already confirmed
    // the C5 runs this protocol and nothing is known to be wrong yet. But an explicit "init" is a
    // real, distinct value the C5 does send while the stack is still coming up, and it must not
    // read back as the same green "READY" state as an actually-initialized stack (the gap ARGUS's
    // P1A audit asked DAEDALUS to confirm against: "stack initializing").
    if (!strcmp(zb ? zbStack : thStack, "init")) return State::Waiting;
    if (runJob[0] && (!strcmp(owner, "ZIGBEE") || !strcmp(owner, "THREAD"))) return State::Scanning;
    if (!strcmp(gov, "RUNNING") || !strcmp(gov, "STOPPING")) return State::Busy;
    if (zb ? !strcmp(zbNet, "formed") : (!strcmp(thRole, "child") || !strcmp(thRole, "router") || !strcmp(thRole, "leader")))
      return State::Attached;
    return State::Ready;
  }
  static const char* stateName(State s) {
    static const char* const n[] = {"OFFLINE", "WAITING", "STALE", "UNSUPPORTED", "FAULT", "SCANNING", "BUSY", "ATTACHED", "READY"};
    return n[uint8_t(s)];
  }
  void forgetJob() { job[0] = jobOp[0] = jobState[0] = jobCode[0] = jobDetail[0] = 0; jobRecords = jobPages = 0; }
  bool jobRunning() const { return job[0] && !strcmp(jobState, "running"); }
  void clearRows() { rowCount = 0; page = pages = total = 0; }
  void transportFail(uint32_t now, const char* why) {
    failAt = now ? now : 1; snprintf(failText, sizeof failText, "%s", why ? why : "no frame");
    foreign = false; foreignText[0] = 0;
  }
  // The C5 answered with a well-formed frame that is not NH-MESH (for example "ERR UNKNOWN OR UNAVAILABLE COMMAND").
  // Whatever capability/profile set we previously learned no longer describes this peer -- it was reflashed to a
  // different image, or its mesh stack dropped out -- so invalidate it here rather than let MeshDeck keep
  // rendering a stale Zigbee/Thread profile under a now-foreign peer. Clearing capsSeen also re-arms periodic
  // capability rediscovery (capsRetryMs() still backs it off while foreign, since only a reflash changes this).
  void foreignFrame(uint32_t now, const char* firstLine) {
    transportFail(now, "not NH-MESH"); foreign = true;
    size_t k = 0;
    if (firstLine) for (; firstLine[k] && k < sizeof foreignText - 1; ++k) { unsigned char v = (unsigned char)firstLine[k]; foreignText[k] = (v >= 32 && v <= 126) ? char(v) : '.'; }
    foreignText[k] = 0;
    capsSeen = false; capsAt = 0; proto[0] = 0; profile[0] = 0; features[0] = 0;
    // Clearing the *Seen flags alone is not enough: state() reads gov/zbNet/thRole etc.
    // directly (gated on capsSeen+runs(tab), never on zbSeen/statusSeen), so a stale
    // zbNet=="formed" from before this peer went foreign would still read back as
    // Attached the instant a fresh CAPS arrives, before any fresh status/zb.state/
    // th.state has been seen in this new epoch. Clear the values those paths read, not
    // just the flags, so recovery starts from Ready/Unsupported like a first discovery.
    zbSeen = false; thSeen = false; statusSeen = false;
    gov[0] = 0; owner[0] = 0; runJob[0] = 0; fault[0] = 0; heap = 0; heapMin = 0;
    wifiUp = false; wifiRssi = 0;
    zbStack[0] = 0; zbNet[0] = 0; zbPan[0] = 0; zbNote[0] = 0;
    zbCh = zbPermit = zbDevices = zbReports = 0;
    thStack[0] = 0; thRole[0] = 0; thName[0] = 0; thPan[0] = 0; thRloc[0] = 0; thNote[0] = 0;
    thCh = 0; thDataset = false;
    forgetJob(); clearRows();
  }
  // A C5 image without NH-MESH only changes by USB reflash: ask again rarely and skip MESH STATUS meanwhile.
  uint32_t capsRetryMs() const { return foreign ? 60000u : 10000u; }
  bool wantsStatus() const { return !foreign; }

  void addRow(const char* kind, const char* text, const char* key) {
    if (rowCount >= sizeof rows / sizeof rows[0]) return;
    Row& r = rows[rowCount++];
    snprintf(r.text, sizeof r.text, "%s", text);
    snprintf(r.key, sizeof r.key, "%s", key ? key : "");
    snprintf(r.kind, sizeof r.kind, "%s", kind);
  }

  // Formats one data record into a display row. Unknown types are shown
  // generically rather than dropped.
  void recordRow(const char* l, const char* t) {
    char a[48]{}, b[48]{}, c[48]{}, d[24]{}, s[8]{}, text[128];
    int32_t rssi = 0; uint32_t u = 0, v = 0; bool f = false;
    if (!strcmp(t, "zb.net")) {
      field(l, "pan", a, sizeof a); shortText(a, s, sizeof s); fieldU32(l, "ch", u); fieldInt(l, "rssi", rssi);
      fieldU32(l, "lqi", v); fieldBool(l, "permit", f);
      snprintf(text, sizeof text, "CH%02lu PAN %s %ld dBm L%lu%s", (unsigned long)u, s, (long)rssi, (unsigned long)v, f ? " OPEN" : "");
      addRow(t, text, a);
    } else if (!strcmp(t, "zb.ed") || !strcmp(t, "th.ed")) {
      fieldU32(l, "ch", u); fieldInt(l, "max_rssi", rssi);
      snprintf(text, sizeof text, "CH%02lu ENERGY %ld dBm", (unsigned long)u, (long)rssi); addRow(t, text, nullptr);
    } else if (!strcmp(t, "zb.dev")) {
      field(l, "short", a, sizeof a); shortText(a, s, sizeof s); field(l, "type", b, sizeof b); field(l, "state", c, sizeof c); field(l, "eps", d, sizeof d);
      snprintf(text, sizeof text, "%s %-3.3s %-7.7s EP %.16s", s, b, c, d[0] ? d : "-"); addRow(t, text, a);
    } else if (!strcmp(t, "zb.ep")) {
      fieldU32(l, "ep", u); field(l, "prof", a, sizeof a); field(l, "dev", b, sizeof b); field(l, "in", c, sizeof c);
      char ps[8], ds[8]; shortText(a, ps, sizeof ps); shortText(b, ds, sizeof ds);
      snprintf(text, sizeof text, "EP%lu %s/%s IN %.18s", (unsigned long)u, ps, ds, c);
      char key[12]; snprintf(key, sizeof key, "%lu", (unsigned long)(u & 0xff)); addRow(t, text, key);
    } else if (!strcmp(t, "zb.attr")) {
      field(l, "cl", a, sizeof a); field(l, "attr", b, sizeof b); field(l, "st", c, sizeof c); field(l, "val", d, sizeof d);
      char cs[8], as[8]; shortText(a, cs, sizeof cs); shortText(b, as, sizeof as);
      if (!strcmp(c, "0x00")) snprintf(text, sizeof text, "%s/%s = %s", cs, as, d);
      else snprintf(text, sizeof text, "%s/%s STATUS %s", cs, as, c);
      addRow(t, text, nullptr);
    } else if (!strcmp(t, "zb.nbr")) {
      field(l, "short", a, sizeof a); shortText(a, s, sizeof s); field(l, "type", b, sizeof b); field(l, "rel", c, sizeof c); fieldU32(l, "lqi", u);
      snprintf(text, sizeof text, "%s %-3s %-8s LQI %lu", s, b, c, (unsigned long)u); addRow(t, text, a);
    } else if (!strcmp(t, "zb.report")) {
      field(l, "short", a, sizeof a); shortText(a, s, sizeof s); field(l, "cl", b, sizeof b); field(l, "val", d, sizeof d); fieldU32(l, "age", u);
      char cs[8]; shortText(b, cs, sizeof cs);
      snprintf(text, sizeof text, "%s %s %s %lus", s, cs, d, (unsigned long)(u / 1000)); addRow(t, text, a);
    } else if (!strcmp(t, "zb.cmd")) {
      field(l, "cmd", a, sizeof a); field(l, "st", b, sizeof b);
      snprintf(text, sizeof text, "CMD %s DEFAULT RSP %s", a, b); addRow(t, text, nullptr);
    } else if (!strcmp(t, "th.net")) {
      field(l, "name", a, sizeof a); fieldU32(l, "ch", u); fieldInt(l, "rssi", rssi);
      snprintf(text, sizeof text, "%.16s CH%lu %ld dBm", a, (unsigned long)u, (long)rssi); addRow(t, text, nullptr);
    } else if (!strcmp(t, "th.nbr")) {
      field(l, "rloc", a, sizeof a); shortText(a, s, sizeof s); fieldInt(l, "rssi", rssi); fieldU32(l, "age", u); fieldBool(l, "child", f);
      snprintf(text, sizeof text, "%s %s %ld dBm AGE %lus", s, f ? "CHILD " : "ROUTER", (long)rssi, (unsigned long)u); addRow(t, text, nullptr);
    } else if (!strcmp(t, "th.router")) {
      fieldU32(l, "id", u); field(l, "rloc", a, sizeof a); shortText(a, s, sizeof s); field(l, "src", b, sizeof b);
      snprintf(text, sizeof text, "R%02lu %s %s", (unsigned long)u, s, b); addRow(t, text, nullptr);
    } else if (!strcmp(t, "th.addr")) {
      field(l, "addr", a, sizeof a); field(l, "scope", b, sizeof b);
      snprintf(text, sizeof text, "%.28s %s", a, b); addRow(t, text, a);
    } else if (!strcmp(t, "th.ping")) {
      fieldU32(l, "seq", u); fieldU32(l, "rtt", v);
      snprintf(text, sizeof text, "ECHO SEQ %lu RTT %lu ms", (unsigned long)u, (unsigned long)v); addRow(t, text, nullptr);
    } else if (!strcmp(t, "th.pingsum")) {
      uint32_t sent = 0, recv = 0, avg = 0; fieldU32(l, "sent", sent); fieldU32(l, "recv", recv); fieldU32(l, "avg", avg);
      snprintf(text, sizeof text, "PING %lu/%lu AVG %lu ms", (unsigned long)recv, (unsigned long)sent, (unsigned long)avg); addRow(t, text, nullptr);
    } else if (!strcmp(t, "th.svc")) {
      fieldU32(l, "rtt", u); snprintf(text, sizeof text, "UDP ECHO OK %lu ms", (unsigned long)u); addRow(t, text, nullptr);
    } else if (!strcmp(t, "th.attached") || !strcmp(t, "zb.formed")) {
      field(l, !strcmp(t, "th.attached") ? "role" : "pan", a, sizeof a); fieldU32(l, "ch", u);
      snprintf(text, sizeof text, "%s %s CH%lu", !strcmp(t, "th.attached") ? "ATTACHED" : "FORMED PAN", a, (unsigned long)u); addRow(t, text, nullptr);
    } else if (!strcmp(t, "th.br")) {
      addRow(t, "BORDER ROUTER: NOT CONFIGURED", nullptr);
    } else if (!strcmp(t, "err")) {
      field(l, "code", a, sizeof a); field(l, "detail", b, sizeof b);
      snprintf(text, sizeof text, "%s %.30s", a, b); addRow(t, text, nullptr);
    } else {
      field(l, "note", a, sizeof a);
      snprintf(text, sizeof text, "%.12s %.26s", t, a); addRow(t, text, nullptr);
    }
  }

  // Applies a completed frame body. Returns false (model unchanged except the
  // transport failure stamp) if the first line is not a valid NH-MESH header.
  bool apply(const char* body, uint32_t now, bool complete) {
    if (!complete || !body) { transportFail(now, "incomplete frame"); return false; }
    char line[513];
    const char* p = body; bool first = true; bool rowsReset = false;
    while (*p) {
      const char* e = strchr(p, '\n'); size_t n = e ? size_t(e - p) : strlen(p);
      if (n >= sizeof line) n = sizeof line - 1;
      memcpy(line, p, n); line[n] = 0;
      p = e ? e + 1 : p + n;
      if (!n) continue;
      char t[16];
      if (!field(line, "t", t, sizeof t)) { if (first) { foreignFrame(now, line); return false; } continue; }
      if (first) {
        uint32_t ver = 0;
        if (strcmp(t, "hdr") || !fieldU32(line, "v", ver) || ver != 1) { transportFail(now, "bad header"); return false; }
        first = false;
        char b[9]{}; copyField(line, "boot", b);
        bootChanged = boot[0] && b[0] && strcmp(b, boot);
        if (bootChanged) { capsSeen = false; job[0] = 0; clearRows(); }
        if (b[0]) memcpy(boot, b, sizeof boot);
        fieldBool(line, "ok", lastOk); copyField(line, "op", lastOp); copyField(line, "code", lastCode);
        copyField(line, "detail", lastDetail); fieldU32(line, "seq", seq);
        char pr[8]{}; copyField(line, "profile", pr); if (pr[0]) memcpy(profile, pr, sizeof profile);
        char fwv[40]{}; copyField(line, "fw", fwv); if (fwv[0]) memcpy(fw, fwv, sizeof fw);
        lastAt = okAt = now ? now : 1; foreign = false; foreignText[0] = 0;
        if (!strcmp(lastOp, "page") || !strcmp(lastOp, "list")) { rowCount = 0; rowsReset = true; page = pages = total = 0; }
        // A signed operation answers synchronously or starts its own job; either
        // way an earlier job's results must not be mistaken for its outcome.
        if (!strcmp(lastOp, "x") || !strcmp(lastOp, "do")) forgetJob();
        continue;
      }
      if (!strcmp(t, "caps")) {
        capsSeen = true; capsAt = now; copyField(line, "proto", proto); copyField(line, "features", features);
        fieldBool(line, "key", c5Key); fieldU32(line, "ctr", c5Ctr);
      } else if (!strcmp(t, "status")) {
        statusSeen = true; statusAt = now; copyField(line, "gov", gov); copyField(line, "owner", owner);
        copyField(line, "job", runJob); copyField(line, "fault", fault); fieldU32(line, "heap", heap); fieldU32(line, "heap_min", heapMin);
      } else if (!strcmp(t, "wifi")) {
        fieldBool(line, "up", wifiUp); fieldInt(line, "rssi", wifiRssi);
      } else if (!strcmp(t, "zb.state")) {
        zbSeen = true; copyField(line, "stack", zbStack); copyField(line, "net", zbNet); copyField(line, "note", zbNote);
        char pan[12]{}; copyField(line, "pan", pan); shortText(pan, zbPan, sizeof zbPan);
        zbCh = 0; fieldU32(line, "ch", zbCh); fieldU32(line, "permit", zbPermit); fieldU32(line, "devices", zbDevices); fieldU32(line, "reports", zbReports);
      } else if (!strcmp(t, "th.state")) {
        thSeen = true; copyField(line, "stack", thStack); copyField(line, "role", thRole); copyField(line, "name", thName); copyField(line, "note", thNote);
        char pan[12]{}, rl[12]{}; copyField(line, "pan", pan); shortText(pan, thPan, sizeof thPan); copyField(line, "rloc", rl); shortText(rl, thRloc, sizeof thRloc);
        thCh = 0; fieldU32(line, "ch", thCh); thDataset = false; fieldBool(line, "dataset", thDataset);
      } else if (!strcmp(t, "job")) {
        copyField(line, "job", job); copyField(line, "op", jobOp); copyField(line, "state", jobState); copyField(line, "code", jobCode);
        copyField(line, "detail", jobDetail); fieldU32(line, "records", jobRecords); fieldU32(line, "pages", jobPages); fieldBool(line, "mut", jobMut);
      } else if (!strcmp(t, "page")) {
        fieldU32(line, "page", page); fieldU32(line, "pages", pages); fieldU32(line, "total", total);
      } else {
        if (!rowsReset) { rowCount = 0; rowsReset = true; }
        recordRow(line, t);
      }
    }
    if (first) { transportFail(now, "empty frame"); return false; }
    return true;
  }
};

}  // namespace Mesh
}  // namespace NH
