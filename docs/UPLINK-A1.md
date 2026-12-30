# NH UPLINK — A1 shared input session

Scope: PHOSPHOR Cardputer ADV physical keyboard to the **existing**
Guition JC4880P443C P4/C6 WEXP-32 touchscreen terminal. LOCAL remains
standalone. No NEXUS, ATLAS, Mac, Internet or secondary interpreter.

## Baselines observed

- Night-Heron main: `335132a7e4151dce12a1720470aeca855caae7da`
- Shared `firmware/shared/LinkInput.h` blob:
  `c6eb8d002a7c8f17c1ec1fc8f20bae635bd9602f` (unchanged)
- ESP32-P4-C6 main: `dea7500d60003d5b52875080fc4522f4ddc870cc`;
  `src/main.cpp` blob `8ae5366e9f7123e97c40404fb493d25792979699`.
  Touch keyboard calls LVGL textarea operations, then `submit()` ->
  `execute()`. USB has its own line editor and the same `execute()`.
- PHOSPHOR `firmware/R03.0/src/main.cpp` blob
  `22faa1057fc63f070a7fd9789aab3281a38bad52`: existing native terminal,
  `keyboardTick()`, and ADVian SSH. Existing SSH is not a P4 native
  keyboard receiver.

## Implemented in this draft

`LinkSession.h`: portable, fixed-capacity input ownership/state gate
layered on the unchanged 7-byte LinkInput v1 event. No transport, UI,
firmware entrypoint, secret, server, or build target is enabled or modified.

Default queue 32 events; projected line cap 127 printable ASCII
characters, consistent with the ADV KeyboardLine limit; 20 s pending
consent window; 15 s active lease. Values are provisional, not hardware
benchmarks. Text, Enter, Backspace, Left, Right, Escape (clear remote
draft only) work in A1. Up/Down/Home are rejected until their existing
P4 semantics are qualified. Tab, Ctrl chords and UTF-8 are not in v1.
Strict sequence starts at 1, has no gaps, no repeats, no wrap. A failed
frame, full queue, overlength line or adapter failure invalidates the
session, discards queued events and requires foreground cleanup before
another pairing. Heartbeats never authorize a session. Lease expiry
uses monotonic millis, including rollover. A command already executed
cannot be undone by subsequent disconnect; never blindly retransmit
after an uncertain outcome.

## Required adapters (not implemented here)

1. Choose authenticated **encrypted** direct Wi-Fi transport; bind a
   fresh unique 64-bit-or-stronger session identity to the authenticated
   channel and pair only with the intended peer. Prefer an established TLS
   implementation with explicit peer verification and local enrollment.
   Do not reuse the existing HMAC-only module-control port as a keyboard
   session. No listening server without a locally enabled pairing window.
   Start with the existing trusted local Wi-Fi path; P4-hosted AP
   capability is a separate hardware qualification.
2. P4 local consent UI identifies the specific pending peer/session.
   A physical confirmation authorizes that exact session ONLY while
   Terminal is open, the local and USB drafts are empty, protected
   entry is inactive, and no incompatible operation is in progress.
   Only within the main LVGL owner: present consent, approve, hide
   virtual keyboard, show a persistent remote indicator, apply events
   via the existing textarea operations and `submit()` -> `execute()`.
   No second interpreter, no task-thread LVGL calls. Revalidate focus
   and protected state before every event; if a dispatched command
   enters Wi-Fi credential setup, relinquish remote ownership before
   any following key, without clearing the local protected field.
3. Local touch, Home and USB input win before remote queue draining.
   Tear down the remote session, erase only the remote-owned incomplete
   draft, preserve any new local draft and restore prior keyboard layout.
   Transport worker may communicate only via bounded mailbox; any
   mailbox overflow, authentication failure or disconnect for the
   active session must be observed BEFORE another remote event is
   applied. Drain bounded events per foreground tick. The worker must
   never call InputSession, LVGL or the dispatcher directly.
4. ADV: separate P4 KYBD session mode, explicit local target selection,
   mapped key edges, no duplicate key-repeat/Enter; local escape leaves
   the session. Generate contiguous sequence numbers only for mapped
   events. On queue failure or loss, report disconnected/uncertain;
   don't retry commands. Keep existing LOCAL/SSH behavior, coexist
   with existing radio guards and preserve PHOSPHOR NEON.

## Validation

Host checks from repository root:

```sh
g++ -std=c++14 -Wall -Wextra -Werror -pedantic firmware/shared/tests/link_input.cpp -o /tmp/nh_link_input
/tmp/nh_link_input
g++ -std=c++14 -Wall -Wextra -Werror -pedantic firmware/shared/tests/link_session.cpp -o /tmp/nh_link_session
/tmp/nh_link_session
```

Existing codec test passed and 12 synthetic session scenarios passed
with the plain host compiler; AddressSanitizer and UndefinedBehaviorSanitizer
also passed with leak detection disabled (host ptrace limitation).
The test editor is a synthetic sink, NOT LVGL or the P4 command engine.
No ESP32 firmware build, actual pairing, command, touch, hardware,
flash or deployment has occurred.

A1 board acceptance after independent review and exact candidate builds:
physical pair approval; virtual keyboard hidden; ADV types HELP and
Enter; actual P4 dispatcher runs once; response appears on P4; disconnect
restores local controls. Also exercise partial input, bad sequence,
queue/line limit, disconnect, local override, protected entry, Home,
re-pair, and offline ADV. Preserve both recovery images. Existing
merge/flash quorum remains mandatory.
