<p align="center">
  <img src="assets/night-heron/hero.svg" alt="Night Heron — Field Intelligence System" width="100%">
</p>

<p align="center">
  <a href="https://github.com/24gb86mgyr-cmd/Night-Heron/actions/workflows/night-heron-compatibility.yml"><img src="https://github.com/24gb86mgyr-cmd/Night-Heron/actions/workflows/night-heron-compatibility.yml/badge.svg?branch=main" alt="Main branch CI"></a>
  <a href="releases/NH-1.2-RC1/RELEASE.md"><img src="https://img.shields.io/badge/firmware-NH--1.2--RC1-9bff5c?style=flat-square&amp;labelColor=16101e" alt="NH-1.2-RC1"></a>
  <img src="https://img.shields.io/badge/protocol-CLI4-c28aff?style=flat-square&amp;labelColor=16101e" alt="CLI4 protocol">
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-MIT-e7b451?style=flat-square&amp;labelColor=16101e" alt="MIT license"></a>
  <a href="https://24gb86mgyr-cmd.github.io/Night-Heron/"><img src="https://img.shields.io/badge/%E2%9A%A1-Flash%20NH--1.1%20in%20your%20browser-39ff7a?style=flat-square&amp;labelColor=0d140e" alt="One-click browser flasher for NH-1.1"></a>
</p>

<p align="center">
  <a href="#system-architecture">Architecture</a> · <a href="#instrument-suite">Instruments</a> · <a href="#release-status">Release status</a> · <a href="#quick-start">Quick start</a> · <a href="#engineering-and-validation">Engineering</a>
</p>

# Night Heron

**A modular embedded field intelligence platform built around the M5Stack Cardputer ADV and an independent ESP32-C5 wireless coprocessor.**

Night Heron combines local hardware instrumentation, bounded remote diagnostics, a native handheld command interface and a synchronized browser operations lab. Its two processors retain independent firmware, memory and reset domains, while an application-level TCP bridge extends the S3 with C5 capabilities.

The project emphasizes reproducible builds, explicit instrument control, recoverable deployment and local-first evidence. It grew from an experimental financial terminal into a broader embedded systems platform; the original market research remains a distinct, historical workstream.

## Release status

| Component | Current position |
| --- | --- |
| **PHOSPHOR** (Cardputer ADV) | NH-1.2-RC1: the 14 December look at a readable size, console Terminal, DICTIONARY, SSH to the Pi, MeshCore pager. Compiled and tested in CI |
| **SENTINEL** (ESP32-C5) | Unchanged by this release; no C5 reflash |
| **Operations Lab** | Eight instruments, Evidence Workbench, and FLASH over the Mac's USB port (not yet used on hardware) |
| **NEXUS** (Orange Pi) | Unchanged. New: [`pi/nh`](pi/README.md), a read-only status and preflight helper for a 23x5 SSH screen |
| **Hardware acceptance** | **NH-1.2-RC1 has not run on hardware.** NH-1.0 browser installation reported complete by owner. The browser installer stays on NH-1.1 |

**NH-1.2-RC1 — December 23, 2026:** [Release notes and bench checklist](releases/NH-1.2-RC1/RELEASE.md). Release candidate, not a final release.

**December 10, 2026 — R03.2 qualification:** [PR #3](https://github.com/24gb86mgyr-cmd/Night-Heron/pull/3) · [Passing CI run #5](https://github.com/24gb86mgyr-cmd/Night-Heron/actions/runs/48499662144) · [Source at tested commit](https://github.com/24gb86mgyr-cmd/Night-Heron/tree/d7dbb61523aa751a49e75df517a36777e8d7f500) · [Build artifact](https://github.com/24gb86mgyr-cmd/Night-Heron/actions/runs/48499662144/artifacts/16378964886) (GitHub sign-in and retention apply).

This is a compiled development candidate, not a hardware-qualified production release. The source directory and archived binary retain the R03.0 name for installer compatibility; BUILD and the USB greeting report the release name; VERSION keeps the older R03.2 name, because the Lab and saved sessions match on it.

**NH-1.1 / R03.5.2 PHOSPHOR — December 14, 2026:** [PR #11](https://github.com/24gb86mgyr-cmd/Night-Heron/pull/11) · [Passing CI](https://github.com/24gb86mgyr-cmd/Night-Heron/actions/runs/49260072510) · [Pinned source](https://github.com/24gb86mgyr-cmd/Night-Heron/tree/20f1d808de0a8c80f0679632b8a70426617e1f7c) · [Instrument changes](firmware/R03.0/docs/PHOSPHOR-R0352.md). The 16-card carousel includes Zigbee/Thread status, SENTINEL, Evidence and NEXUS. Thread/NEXUS capabilities remain unverified or planned. No C5 firmware change. Physical qualification outstanding.

**NH-MESH-01 / Zigbee + Thread — candidate, not flashed:** SENTINEL mesh firmware with WEXP, Zigbee and Thread images ([`firmware/c5`](firmware/c5/README.md), protocol in [`PROTOCOL-MESH.md`](firmware/c5/PROTOCOL-MESH.md)); PHOSPHOR R03.8.0 with a working ZIGBEE/THREAD card 15 and `ZT` CLI ([notes](firmware/R03.0/docs/PHOSPHOR-R0380.md)); a Web Serial Lab instrument; and [NEXUS](nexus/README.md) for the Orange Pi (FABRIC, OBSERVER, CHRONICLE, MQTT). Compiled and tested in CI only. The web flasher stays on NH-1.1 until the bench run in the C5 README passes.

## System architecture

<img src="assets/night-heron/architecture.svg" width="100%" alt="S3 host, C5 coprocessor, USB Lab and offline evidence architecture">

| Layer | Responsibility |
| --- | --- |
| Edge | ESP32-S3 handheld UI, NFC, LoRa/GNSS, BLE, Wi-Fi, diagnostics and RAM evidence |
| WEXP | Independent ESP32-C5 dual-band wireless diagnostics over framed TCP/2323 |
| Contract | Generated C++/JavaScript/JSON/CSS interface specification; 12 modules, CLI4 and survey format |
| Lab | Local Web Serial interface, instrument status, command dictionary and session export |
| Evidence | Offline import and comparison of CLI4 session exports; reported compatibility checks |

The C5 route uses request identifiers, bounded frame parsing, timeouts and a diagnostic allowlist. R03.2 adds peer-version observation after verified PING, freshness expiry and isolation from manual command results. A recognized version is not device authentication. See [WEXP interoperability](docs/WEXP-INTEROP.md) and the [companion C5 project](https://github.com/24gb86mgyr-cmd/BitPirateC5WirelessExpander).

## Instrument suite

<p align="center"><img src="firmware/R03.0/assets/carousel-preview.png" alt="Actual firmware artwork preview showing all twelve instrument carousel screens" width="100%"></p>

<details><summary>Original Night Heron boot artwork</summary>
<p align="center"><img src="firmware/R03.0/assets/boot-original.png" alt="Original Night Heron boot artwork: heron emblem in gold on black" width="480"></p>
</details>

| Instrument | Function |
| --- | --- |
| Terminal / Dictionary | Native command entry, bounded scrollback, scoped help and aliases |
| WEXP / Wi-Fi | Framed C5 diagnostics and bounded, explicitly started S3/C5 survey; results may be partial |
| NFC | ST25R3916 local NFC-A workflows with firmware safety interlocks |
| Radio | SX1262 LoRa receive and GNSS status/acquisition; guarded test operations |
| BLE / Bus | Local Bluetooth discovery and bus diagnostics |
| Power / System | ADC estimates, heap, uptime, reset state and health |
| Console / Settings | Device and Lab contract diagnostics, display and configuration controls |

The artwork is from the actual repository; the architecture graphic above is explanatory, not a screenshot. No claim of simultaneous peripheral operation or universal hardware support is made.

## On-device evidence · R03.2

The firmware can retain **64 numeric health observations** in a volatile ring, sample periodically every five seconds or on observed state/fault changes (minimum 250 ms), and freeze a generation-tagged snapshot for paginated reading.

```text
C5 PEER
LAB EVIDENCE STATUS
LAB EVIDENCE SNAPSHOT
LAB EVIDENCE PAGE 1
```

The journal includes heap, power estimates, C5 reachability, GNSS fix availability, NFC/radio state and counters, not raw payloads, coordinates or network identifiers. The snapshot can contain up to eight pages; all pages must share boot and snapshot identifiers. Reboot clears the RAM journal.

[Edge protocol and implementation notes](firmware/R03.0/docs/EDGE-R032.md) · [Journal source](firmware/R03.0/src/EdgeEvidence.h) · [Peer parser](firmware/R03.0/src/C5Peer.h)

## Synchronized Lab & Evidence Workbench

The paired browser Lab uses local USB Web Serial at 115200 baud, checks the shared CLI4 contract and presents the firmware instrument registry. Matching firmware supports the merged survey interface. The Evidence Workbench imports one or two session JSON exports and compares the latest recorded response for each command, with timestamps and reported firmware identity.

| Live Lab | Offline Evidence |
| --- | --- |
| [Instrument interface](firmware/R03.0/lab/sync/index.html) | [Evidence Workbench](firmware/R03.0/lab/sync/evidence.html) |
| Explicit commands, timestamped observations | Added / missing / changed / unchanged response text |
| Local session export | Local import and change-index export |

Open both through the local server in Quick start. GitHub source links are not hosted application links. Automated collection of R03.2 journal pages into the Workbench is not yet implemented; the journal is available directly through CLI4. Evidence comparison is not fault diagnosis or cryptographic attestation.

[Lab documentation](firmware/R03.0/lab/sync/README.md) · [Evidence documentation](firmware/R03.0/lab/sync/EVIDENCE-R031.md)

## Quick start

### 0. One-click flash, no build (NH-1.1, browser)

[Flash NH-1.1 from your browser](https://24gb86mgyr-cmd.github.io/Night-Heron/) — Chrome or Edge, Web Serial, nothing to install. Installs the exact [R03.5.2 PHOSPHOR CI-tested candidate](https://github.com/24gb86mgyr-cmd/Night-Heron/actions/runs/49260072510) images (bootloader, partitions, app) to a Cardputer ADV over USB. This is a standalone installation that replaces Launcher and the partition layout; an optional full erase is offered in the installer. Back up any data before installing. [Previous NH-1.0 installer](https://24gb86mgyr-cmd.github.io/Night-Heron/nh-1.0/) remains available. Same safety notes as step 3 apply: this is a compiled candidate, not a hardware-qualified release — preserve a rollback backup first if the device already holds working firmware you care about.

### 1. Download and build (macOS)

[Download the exact R03.5.2 CI-tested source ZIP](https://github.com/24gb86mgyr-cmd/Night-Heron/archive/20f1d808de0a8c80f0679632b8a70426617e1f7c.zip).

```bash
git clone https://github.com/24gb86mgyr-cmd/Night-Heron.git
cd Night-Heron
git checkout 20f1d808de0a8c80f0679632b8a70426617e1f7c
cd firmware/R03.0
bash build-only.sh
```

The build script defaults to the existing `~/.venvs/bitpirate/bin/python` PlatformIO environment. For another installation, set `NH_PYTHON` to its Python executable. Build only; no upload is performed. The archive contains the application, bootloader, partitions and checksums.

### 2. Launch the Lab (no firmware flash required)

From `firmware/R03.0`:

```bash
bash 'lab/sync/Start Lab.command'
```

Open [http://127.0.0.1:8765/](http://127.0.0.1:8765/) in Chrome or Edge. The Evidence Workbench is available from the sidebar or at `/evidence.html`.

### 3. Hardware qualification and recovery

Do not flash simply to explore the browser Lab. Before candidate installation, preserve a verified rollback and full-flash backup, confirm the physical S3 device and live partition map, disconnect competing USB clients and the C5 upload connection, and enter G0 ROM download mode. Use the existing guarded `flash.command` only on its supported standalone layout; never write a standalone app to an incompatible Launcher partition layout. The C5 is not part of this upload.

See [R03.0 deployment and acceptance notes](firmware/R03.0/RELEASE-R030.md), [R03.2 candidate notes](firmware/R03.0/docs/EDGE-R032.md), and the [historical R02.7 rollback documentation](firmware/R03.0/docs/legacy/R027-README.md). A successful build is not permission to bypass installer checks.

## Engineering and validation

**Verified CI measurements — December 10, 2026**, at commit `d7dbb61`.

| Measurement | Result |
| --- | ---: |
| ESP32-S3 application binary | 2,006,480 bytes |
| Static RAM reported by PlatformIO | 97,828 / 327,680 bytes (29.9%) |
| Physical flash utilization reported by PlatformIO | 23.9% |
| Application budget enforced by build script | 3.5 MiB |
| Journal static size bound | <4,300 bytes |

The flash percentage uses physical flash capacity, not the application partition. Runtime heap and actual instrument coexistence require physical testing.

| Automated gate | Result on CI run #5 |
| --- | --- |
| Source SHA-256 verification | PASS |
| Generated interface contract | PASS |
| Native C++ regression suite | PASS |
| Evidence parser / compatibility suite | PASS |
| Chromium / mocked serial integration | PASS |
| Actual ESP32-S3 target build and artifact upload | PASS |
| R03.2 hardware acceptance | NOT YET QUALIFIED |

[Workflow](.github/workflows/night-heron-compatibility.yml) · [Test suite](firmware/R03.0/tests) · [Build script](firmware/R03.0/build-only.sh) · [Shared contract](firmware/R03.0/contract/lab.json)

## Repository map

```text
firmware/R03.0/       Active source tree (R03.5.2 PHOSPHOR)
  src/                Embedded C++ / transport / instruments
  contract/           Shared interface specification
  lab/sync/           Local operations and evidence workspace
  tests/              Native and integration regression tests
releases/             Historical source archives
docs/                 Architecture and interoperability
research/moat/        Historical financial research
web/                  Earlier web terminal prototype
firmware/MicroTerminal/  Historical offline firmware
```

## Development direction

Next priorities: versioned S3/C5 capability discovery, coordinated instrument lifecycle, correlated processor diagnostics, automated device-journal collection and longer hardware endurance testing. These are planned engineering objectives, not shipped features. The complete C5 bridge source is not currently published in the companion repository.

## Historical research and security

The project originated as 10005 / MicroTerminal. [Moat portfolio research](research/moat/2026-11-29/README.md) and the [historical browser terminal](web/) remain research/demo material, not live market prices or investment signals. External Base44 services are linked, not fully migrated.

Use only equipment and networks you own or are authorized to test. The legacy C5 bridge is unauthenticated and unencrypted: keep it on a trusted isolated LAN; do not expose it to the public internet. Local session exports can contain network identifiers and coordinates, so inspect before sharing. The historical Prototype file was previously documented as containing an embedded credential and disabled TLS verification. Treat that credential as exposed, revoke/rotate it and assess Git history; this documentation change does not remediate it. Do not use that prototype as a deployment baseline.

## License and acknowledgments

[MIT license](LICENSE). See [upstream license notice](firmware/R03.0/UPSTREAM-LICENSE.txt) and the corresponding dependency licenses. Built using [M5Stack](https://github.com/m5stack) libraries, [RadioLib](https://github.com/jgromes/RadioLib), and prior [ESP32-Bit-Pirate](https://github.com/geo-tp/ESP32-Bit-Pirate) integration work. Independent project; no endorsement or affiliation is implied.
