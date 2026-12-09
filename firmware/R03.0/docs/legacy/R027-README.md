# R02.7-Standalone candidate

**Current instructions:** [STANDALONE-README.md](STANDALONE-README.md). Build with `bash build-only.sh`; no upload. `bash update-app.sh` performs a guarded application-only update after build. Do not run older migration instructions below.

# R02.6-Interop candidate

See [INTEROP-README.md](INTEROP-README.md) for new compatibility mode behavior and limitations. The following is inherited R02.5 documentation.

# R02.5-Alias source candidate

See [ALIAS-README.md](ALIAS-README.md) for current changes and limitations. The following R02.4 documentation is retained for historical context only; do not run its installation commands on this candidate.

---

# NightHeron-ADV-Unified-R02.4

Use the bundled install-mac.sh on the Mac connected to the Cardputer. This release carries the desktop Lab palette and selected rack styling onto the 240 × 135 display.

Unified R02.2 firmware source candidate. Native tests passed. Target compilation was blocked during toolchain setup. See the repair report before deploying.

Earlier release notes follow.

# Unified R02.1 — physical key mapping regression

R01 mapped up/down to linear previous/next. R02 introduced spatial movement; R02.1 centralizes and tests the actual punctuation decoder. Existing appearance and radio implementation preserved. Build and deploy with the included scripts.

# NIGHT HERON / Unified R02 — Radio & navigation
Source release candidate; not a hardware-qualified binary. Paired with Lab 0.11.2. Direct descendant of R01. Original artwork, display geometry, CLI4 USB protocol, bootloader, partition layout, pinned libraries and persistent Wi-Fi retained. No C5 flash or Base44 writes. Historical CLI4/NFCBench notes are not current installation instructions.

## Build and deploy
1. Disconnect Lab USB and all serial monitors. `bash build-only.sh` compiles native regression suites and runs the pinned PlatformIO ESP32-S3 target build via the existing `$HOME/.venvs/bitpirate/bin/python`. It archives the app, bootloader, partitions, ELF and SHA-256 manifest; no upload. Do not deploy if build fails.
2. Power off, disconnect CAP and NFC with power removed, then connect a reliable USB data cable while holding G0 to enter download mode. `bash deploy.sh` verifies device identity, security state, recovery files, existing layout and a full backup of the current 4 MiB application. Type GO at the prompt. Only the factory application is written; NVS and bootloader are preserved. An already matching app is not written again. The established CLI4 recovery directory must still exist.
3. Reboot normally and validate bare-device operation. `bash rollback.sh previous` restores the verified captured app; `bash rollback.sh cli4` restores the original recovery app. Stop on unexpected reboot, RF shutdown error or unstable USB. Do not disable brownout protection.

## Controls
Launcher: `;` up, `.` down, `,` left, `/` right (also Fn+these keys), real 3-column movement with row/column wrap skipping the unused grid slot. Enter opens, DEL or Fn+backtick exits a panel. Existing 1–9, 0 and S shortcuts remain. In Terminal Fn+up/down = command history; Fn+left/right = output paging. Normal text entry is retained. Radio panel: arrows switch LoRa/GNSS pages; Enter starts the selected instrument; C cancels; G opens/starts GNSS. On LoRa page P toggles default 915 MHz/BW125 vs bench 915 MHz/BW500; T physically arms one packet only for a permitted TX profile; Y requests one fixed `NH-R02` test packet. TX is never automatic. DEL returns home and cancels radio/GPS.
Network W configures Wi-Fi, masked password, previously saved `nh-link` profile reused; R resume, X pause, F forget. No credential embedded. Existing saved-profile auto-start and brownout hold retained. C5 stays at 10.0.0.92:2323 independently.

## CAP pinout / design decisions
M5Stack U201 Cap LoRa868: SX1262 NSS GPIO5, IRQ4, RST3, BUSY6, SCK40, MOSI14, MISO39. GNSS ATGM336H-6N receiver TX to GPIO15, RX to GPIO13, UART1 115200 8N1. U214 Cap LoRa-1262 additionally uses PI4IOE5V6408 at 0x43 on internal GPIO8/9 I2C. Match M5Stack's revision detection; absence of the expander is only a legacy candidate, not hardware proof. SD CS stays high; no SD driver runs. References: https://docs.m5stack.com/en/cap/Cap_LoRa868 ; https://docs.m5stack.com/en/cap/Cap_LoRa-1262 ; https://docs.m5stack.com/en/arduino/projects/cap/cap_lora868 ; https://docs.m5stack.com/en/arduino/m5cardputer/keyboard ; https://github.com/m5stack/M5Cardputer/releases ; https://github.com/jgromes/RadioLib . AirPuter README supplied by user independently confirms UART RX15/115200 and printed navigation keys; no third-party source incorporated.

## Shared CLI (USB / handheld)
`LORA INIT`, `LORA RX`, `LORA STATUS`, `LORA PACKET`, `LORA STOP`, `LORA CONFIG <kHz> <BW-kHz> <SF> <CR-denominator> <sync-hex>`, `LORA TX <hex>`, `GPS START`, `GPS STATUS`, `GPS STOP`, `FIELD STATUS`, `FIELD CANCEL`. `BUILD` returns `Unified R02; CLI4 USB protocol`; `VERSION` remains protocol-compatible `Night Heron ADV 0.1.0-cli4`. USB required for active field commands from Lab; the authenticated LAN console only permits diagnostics, including last received packet.
- RX default 915000 125 9 7 12, user-configurable 868000–923000 kHz, BW125/250/500, SF7–12, CR4/5–4/8, sync word hex. RX window 120 seconds, latest packet <=255 bytes, CRC/read errors, RSSI/SNR from actual packets, no made-up signal. Counter/packet sequence are per RX session. All radio profiles volatile.
- TX one 1–56 byte packet, 2 dBm requested, only restricted 902500–922500 kHz/BW500/SF7–10 profile, requires physical T arm (30 seconds, one use), >=10 s between attempts. `TX COMPLETE` is not a receiver ACK. Always attach correct antenna with power off; use only a compliant authorized test setup, e.g. properly shielded RF bench. These settings are not proof of FCC or other authorization. No unattended transmit, arbitrary RF generation, repeat loop, LoRaWAN or mesh protocol. See https://www.govinfo.gov/content/pkg/CFR-2025-title47-vol1/xhtml/CFR-2025-title47-vol1-sec15-247.html and local rules.
- GNSS acquisition window 10 min, checksum-checked GGA/RMC/GSV, actual coordinates from satellite-derived GGA quality 1–5, altitude/HDOP, satellites used, last GSV talker count, UTC, RMC speed/course and date, TTFF, fix age and UART byte/valid/rejected counters. Invalid/stopped/aged fixes are not live. STOP closes UART reading; does not power off the physical GNSS receiver. No receiver reset/configuration writes. Clear sky required; no fix indoors is not proof of a software defect.
- Field sessions mutually exclusive, temporarily suspend S3 Wi-Fi, settle 500ms, restore previously enabled saved connection on successful safe shutdown. A radio shutdown fault prevents auto-resume. Use USB while field operations run. Lab, C5 and cloud continue independently. NFC and BLE from R01 unchanged; NFC-A test write/emulation still physically gated, BLE passive discovery. No additional NFC protocol or BLE GATT claim.

## Acceptance
Bare S3: verify launcher four directions, all 11 direct shortcuts, terminal Fn history, BUILD and `S3 CHECK` in Lab, saved Wi-Fi and `S3 C5 INFO`. Observe idle reset behavior. With power removed attach CAP and suitable antenna; reconnect normal USB, open RADIO. `LORA INIT` then `LORA STATUS` establishes detected chip; `LORA RX` plus matching own transmitter, poll `LORA STATUS`/`LORA PACKET`, then STOP; verify payload, RSSI/SNR and count. In a permitted bench setup only, choose a matching receiver/profile, physically arm and transmit one test packet; confirm on other receiver, not just TX_DONE. GNSS outdoors `GPS START`, poll `GPS STATUS` until valid live fix or timeout; check UART bytes, UTC, satellites, plausible position, fix age, and STOP. Repeat, check S3 reconnection and C5 direct PING after sessions. Check current build and actual power before retrying after errors. Use the Lab monitor for bounded local observations and export; no cloud location upload.

## Verification boundary
Native pure C++ regression suites passed; Arduino target build and actual CAP, screen, radio, GNSS and power behavior were not tested in the authoring environment. Lab tests use fixtures. Existing S3 NFC/BLE, SD, cloud telemetry, LoRaWAN/mesh remain outside this release's full validation. See VALIDATION.txt.

## R02.4 / Base44 visual alignment
Screenshot-derived plum panel/background palette, ultraviolet active accents, muted lavender labels, pink error status, compact header underline, power statistic cards and matching embedded web console. Existing navigation, boot art and transport are retained. No live market screen is added by this visual-only candidate. Compile and verify before deploying; retain previous app backup.
