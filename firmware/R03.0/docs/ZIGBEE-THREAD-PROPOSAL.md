# Proposal: a 13th carousel instrument for Zigbee/Thread

> **Superseded.** This proposal was replaced by NH-MESH v1 (`src/MeshProtocol.h`, `src/MeshDeck.h`). `ZbPeer.h`, mentioned below, was never wired in and has been removed.

Status: **superseded.** Implemented as the ZIGBEE/THREAD card (R03.8.0, `docs/PHOSPHOR-R0380.md`) backed by `firmware/c5`. Original proposal kept below for history. Previously: **proposal only. Not applied.** This documents exactly what adding a live on-device panel would require, so a maintainer with the physical Cardputer ADV can review and apply it deliberately, rather than having it land as a blind edit in the same change that introduces the still-unvalidated C5-side experiment.

## Why this is a proposal and not a diff already applied

`src/Navigation.h` defines the 12-mode carousel with a compile-time contract:

```
enum class Mode { Standalone, Wexp, Nfc, Radio, Ble, Diagnostics, Power, Bus, Network, Web, Settings, Dictionary };
```

and a `cards[]` array statically asserted to match `MODE_COUNT`. Adding a 13th entry means:

1. Extending the `Mode` enum and `MODE_COUNT`.
2. Adding a `ModeCard{title, detail, availability}` entry to `cards[]`.
3. Adding a matching boot-carousel bitmap/art asset in `CarouselArt.h` (776 KB of embedded art data — not something to hand-edit without a way to confirm the new glyph actually renders correctly on the physical 240x135 screen).
4. Wiring the new mode into whatever grid/paging logic `main.cpp` uses to lay out the 3-column/4-row carousel, and into the input-handling switch that dispatches button presses per mode.
5. Deciding how `ZbPeer.h` (added by this change, standalone) gets polled — most likely a periodic, rate-limited `C5 ZB STATUS` request gated by the same `FieldPolicy`/`PowerStats::monitor.allow()` guards every other radio-adjacent operation already respects, so it can't contend with NFC/BLE/LoRa/Survey activity or run under low heap.

None of that can be done responsibly without a way to see the result on the physical 240x135 screen and confirm the carousel still pages correctly with 13 entries instead of 12. That's exactly the kind of change this project's own `experimental/vXX` + `VALIDATION-*.md` convention exists for, and exactly the kind of change the `night-heron-mac-terminal` skill's `build-only.sh` / `flash.command` workflow is meant to gate before anything reaches the carousel.

## What the panel would show, once wired in

A fourth status line alongside the existing WEXP panel's PING/VERSION/STATUS display, using `ZbPeer::state()`:

```
ZB: READY · COORDINATOR · CH 15      (fresh, state()==Ready)
ZB: NOT OBSERVED                      (never polled)
ZB: STALE                             (older than 5 min — same freshness window as C5Peer)
ZB: FAULT · <note>                    (device reported a fault)
```

Read-only, same as the existing C5 VERSION banner — no action taken from the Cardputer's own UI, no join/pairing triggered from this screen. A full scan would stay a Lab-only operation (`zigbee-thread.html`'s `ZB SCAN` button), not something exposed as a single Cardputer button press, since a scan can take up to the 45-second deadline and the carousel isn't an ideal place to show a multi-row scan table on a 240x135 screen.

## Suggested order of operations for whoever picks this up

1. Get a validation record for the C5-side `experimental/v69/` build first (see that repo's `docs/VALIDATION-v6.9-PENDING.md`) — there's no point wiring a Cardputer panel to a C5 command that doesn't reliably work yet.
2. Prototype the `Navigation.h`/`CarouselArt.h`/`main.cpp` changes above on a branch, build with `build-only.sh`, and confirm on the physical screen before flashing for real use.
3. Wire `ZbPeer` polling behind the existing `FieldPolicy` guard, not as an always-on background poll.
4. Only then promote `experimental/v69/` out of experimental on the C5 side, and update this document's status from "proposal" to "applied, see commit <sha>".
