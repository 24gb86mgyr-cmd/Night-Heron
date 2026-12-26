# NH-1.3 — BLE Workbench

**Status:** A0 contract draft (documentation + fixtures only).  
**Does not modify** the NH-1.2-RC1 qualification baseline (`cd6e0ca`).

Technical lead: JANUS. Coordination: CHANNEL 6.

## Goal

A capability-aware Bluetooth diagnostic suite for investigation of unfamiliar peripherals: discovery, advertisement inspection, signal statistics, GATT exploration, bounded capture, and a dedicated PULSE adapter — without treating a short 5-second demo scan as sufficient engineering tooling.

## Current baseline (audit summary)

| Surface | Today |
| --- | --- |
| PHOSPHOR `BenchBle.h` | Passive 5 s scan, 16 slots, name/address/RSSI; cancel marks fault and requires reboot |
| Dictionary | `BLE SCAN` / `STATUS` / `CANCEL` |
| NEXUS `ble_collector.py` | Bleak, single enrolled peer, Sentinel service-data → SQLite |
| WEXP Mode 13 | NimBLE path; transport/stability still under investigation |
| Pulse repo | Research only |

## Observation schema: `NH-BLE-OBS-1`

See `tests/fixtures/nh_ble_obs_1_example.json`.

Rules:

- Null or omit fields the backend cannot provide.
- Never fabricate manufacturer data, UUIDs, or MAC addresses.
- Platform peripheral IDs (e.g. CoreBluetooth UUIDs) are not physical MACs.
- Aliases are operator-local and must not be published as device identity.
- RSSI is relative; do not present it as distance.

## Command vocabulary (target)

```
BLE> help | status
BLE> scan | scan 5 | scan 15 | scan 30 | scan 60 | scan live | scan passive
BLE> stop
BLE> list | inspect <n> | filter | sort rssi|name|count|seen
BLE> alias | rssi <n>
BLE> connect <n> | services | characteristics | descriptors
BLE> read | write | subscribe | unsubscribe | disconnect
BLE> capture | export | pulse | clear
```

Each platform must report capability lines (`CAP=...`) for operations it actually supports. Unsupported commands return a clear error, not a silent no-op.

Default scan duration: **30 seconds**. Cancel must not require a device reboot.

## Milestones

| ID | Deliverable |
| --- | --- |
| A0 | This document + schema fixture (no firmware change) |
| A1 | PHOSPHOR scanner: durations, cancel-safe, richer AD fields, RSSI stats |
| A2 | PHOSPHOR browser UI + Terminal `BLE>` |
| B0 | WEXP C6 transport proof + Mode 13 stability |
| B1 | WEXP parity subset |
| C | GATT explorer on one proven platform |
| D | PULSE adapter |
| N | NEXUS long capture / session compare |

## Acceptance themes

Nonblocking scan, bounded inventory, clean cancel, radio ownership, connection lifecycle, no regression of unrelated modules. Compare to desktop Bleak sessions qualitatively — identical device counts are not required.

## Privacy

No automatic publication of raw captures or peripheral inventories to public channels.
