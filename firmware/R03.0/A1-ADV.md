# A1 direct wireless keyboard (ARGUS integration draft)

Baseline ADV 4cafe94dc6c8f758bae770df3eebd4ed49b7e425; use existing
canonical shared headers. Adapted GH-CP's available host-tested candidate
(archive SHA256 be4f909b4b1784b90de403d757eac489f6ee664d88caa9f6a914fbc3bb487d1e).
P4 companion: draft #37, 9d7a91236be5d8f2247c221331d916281c218316.

- Local terminal-only command P4 KEY <P4 station IPv4>. Existing P4/ADVian
  SSH commands untouched. No Mac/backend/cloud runtime dependency.
- Same TLS 1.2 PSK AES-128-GCM, port 7443, identity nh-adv-a1, canonical
  19-byte records. A fresh connection per explicit start, no reconnect/retry.
- Worker alone accesses socket/TLS/protocol; nonblocking TCP 5s,
  handshake 10s, OFFER 10s, partial record 3s, send 2s, heartbeat 5s.
  16 event mailbox; overflow, unsupported or ambiguous edit closes link.
- Compare six-digit code on both screens. Press ENTER on ADV, then approve
  matching P4 touchscreen prompt. No input until matching READY.
- Reuse the existing physical added-key filter; printable ASCII, ENTER, DEL,
  Fn left/right. Escape closes locally. Sleep, network loss, incompatible
  job or power state revoke. Existing native bitmap terminal painter and
  colors used for status, no home/card design changes.
- Client caches 32 session IDs within boot (defense-in-depth, not persistent
  security). TLS session binding is the security boundary.
- Copy the actual P4 lab-only ignored include/UplinkLocal.h to ADV
  firmware/R03.0/include/UplinkLocal.h locally. Never commit keys or
  credential-bearing firmware. Missing header disables client.
- Host protocol tests compiled/run C++14 strict warnings: canonical records,
  consent and READY, wrong direction, mismatched session, partial timeout,
  disconnect, replay A->B->A, initial OFFER timeout including wrap PASS.
- Unprovisioned port stubs compile host C++14. ESP32-S3 TLS and physical
  keyboard loop are NOT target-built here; real target compile and hardware
  acceptance remain mandatory. No merge or flash authorized.

Build from firmware/R03.0 with provisioned ignored header:
pio run -e cardputer-adv -j 2
