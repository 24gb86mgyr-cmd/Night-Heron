# Night Heron

**Markets · Economics · Intelligence · Hardware Lab**

Night Heron is the unified identity for the independent Cardputer ADV / ESP32-C5 terminal and its web lab. [Micro Ticker Flow](https://micro-ticker-flow.base44.app/) is the visual and workflow reference.

## Current development target

- Firmware: Unified R02.4, ultraviolet / institutional noir visual refresh. Native tests and ESP32-S3 compilation passed on the owner's Mac on 2026-12-07; physical acceptance remains pending.
- Local web lab: 0.11.6 source baseline; full Base44 source merger is not yet complete.
- ESP32-C5: preserve existing bridge firmware; do not erase or flash it as part of S3 migration.
- Standalone installation: existing launcher partition layout is incompatible. Back up the entire S3 flash before replacing bootloader, partition table and app. No application-only write at 0x10000 into the old layout.

The R02.4 source archive and migration scripts are not yet committed to this repository. The historical source below remains available until the import is completed. Do not treat the old sketch as R02.4.

## Historical baseline (10005 / MicroTerminal)

10005 is an independent financial intelligence product in development. The Cardputer ADV is its first hardware reference client, not the entire product. No affiliation with Bloomberg or any exchange is claimed.

| Component | Purpose | Status |
| --- | --- | --- |
| 10005 Terminal | Browser-based research and market interface | Private offline web candidate |
| 10005 Embedded | Cardputer ADV reference client | Offline firmware candidate |
| 10005 Data | Acquisition, normalization, storage and provenance | Planned |
| 10005 API | Controlled programmatic delivery | Planned |

The existing repository name and sketch path are retained for compatibility. They are not the product name.

## Local web terminal

Run `python3 -m http.server 8000 --bind 127.0.0.1 --directory web` from the repository root and open http://127.0.0.1:8000. See [local preview and acceptance](docs/WEB.md). The website uses demo data only and includes an opt-in USB serial interface. No public deployment.

## Historical baseline: v0.1.1-demo (uncompiled candidate)

The first milestone isolates display, keyboard and watchlist navigation from all network services. Quotes are fixed illustrative values, explicitly labeled DEMO / OFFLINE. They are not current prices or investment signals.

- 12 sample rows; bounded scrolling, page navigation and refresh.
- Amber financial terminal theme, market and about views.
- Bounded case-insensitive USB command interface and framed demo tape export.
- Portable data-provider fixture and parser tests; see [build gate](docs/BUILD.md) and [serial protocol](docs/SERIAL.md).
- Landscape display detection and orientation toggle.
- Off-screen rendering with direct-draw fallback.
- USB serial diagnostics at 115200 baud (when USB CDC is available).
- No Wi-Fi, credentials, live market calls, Base44 or ArduinoJson dependencies.

[Arduino sketch](firmware/MicroTerminal/MicroTerminal.ino) · [Hardware acceptance](docs/ACCEPTANCE.md) · [Architecture and next steps](docs/ARCHITECTURE.md)

## Build

1. Preserve the working BitPirate / Wireless Expander source and flashable binary before replacing firmware on the Cardputer. Do not flash if you cannot restore it.
2. Install the M5Stack board package in Arduino IDE and select **M5Cardputer**. Install an ADV-compatible M5Cardputer library and its declared dependencies (M5Unified, M5GFX). See the [official Arduino guide](https://docs.m5stack.com/en/arduino/m5cardputer/program) and [library](https://github.com/m5stack/M5Cardputer).
3. Clone this private repository locally, open firmware/MicroTerminal/MicroTerminal.ino and Verify. Record the actual installed core/library versions and flash settings.
4. Upload only to the Cardputer, using its verified download-mode serial port. Disconnect the ESP32-C5 from the computer first. Follow the official board instructions. Restore the prior firmware if acceptance fails.

No binary is supplied and this candidate has not yet been cross-compiled or tested on a physical Cardputer.

## Research foundation

[The Moat Portfolio — 2026-11-29 research snapshot](research/moat/2026-11-29/README.md) documents the proposed five-factor franchise-quality methodology, original historical GS scenario and separate proposed JPM scenario. The structured snapshot is research-only, not live market data or an implemented scoring engine. The original PDF remains to be archived separately.

## Privacy

10005 remains a private development project. No public distribution or release is authorized at this stage.

## Original prototype

The historical Prototype file remains in the private repo for reference, but it is not the baseline. It contains an embedded feed access credential and disables TLS verification. Treat the credential as exposed: revoke/rotate it before reuse, do not copy it into new code, and keep the repository private. Rotation and history cleanup are owner-managed follow-up actions.

## License

MIT. See LICENSE.
