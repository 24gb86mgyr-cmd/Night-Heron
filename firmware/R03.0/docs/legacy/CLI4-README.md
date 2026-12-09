# Night Heron ADV 0.1.0-cli4 — unified candidate

CLI3 baseline with original v0.0.6 three-icon carousel, live power sampling, masked Wi-Fi setup, isolated local HTTP console and direct C5 diagnostics. Original BootArt.h, NFC driver, partition CSV and platformio.ini unchanged. Boot art 15 seconds, idle 60 seconds, dimmed artwork, first key wakes without executing. No Wi-Fi or NFC initialization at boot. No C5 firmware changes.

## Build / deploy (macOS)

Run `bash build-only.sh` first. This runs native tests, uses the existing bitpirate PlatformIO environment, enforces 3.5 MiB app budget and archives binaries, hashes, ELF and source. Do not flash on any failure. Close serial monitors, disconnect C5 USB, enter G0 download mode, run `bash flash-app.sh`. Requires the CLI3 release referenced by its latest-release.txt (override NH_OLD_RELEASE with exact archived path if necessary). Verifies device MAC, security state, manifest, original bootloader and partitions, and current application bytes; freezes an independent CLI3 rollback copy before asking GO. Only factory app at 0x10000 is written; verifies afterward. Reboot manually. For rollback use `bash rollback-app.sh` in download mode and type ROLLBACK. It uses the frozen CLI3 copy. `bash rollback-cli2.sh` retains the prior pinned CLI2 fallback. Never bypass failed guards.

## Controls

Carousel comma/slash or semicolon/period, Enter opens, Backspace exits. Standalone MENU or empty backtick returns home. Existing aliases, dictionary, scrollback and history retained. `D C5` lists bridge commands. Power samples every 500 ms while its instrument is active (pauses on idle); R resets. ADC estimate only; not battery percentage.

## Direct C5

Open NETWORK, press W, enter case-sensitive 2.4 GHz SSID, Enter, enter masked password, Enter. No credentials in CLI history or saved config; RAM only. A 15-second join limit; X disconnects; leaving NETWORK retains STA so WEXP can run. The S3 needs a 2.4 GHz network with LAN reachability to the C5 (which may remain on 5 GHz). No auto reconnect or auto heartbeat. Open WEXP, comma/slash select command, Enter sends, C cancels, semicolon/period page output, Backspace cancels and exits. Or from standalone/USB: `C5 PING`, `C5 RESULT`, `C5 STATUS`, `C5 RESULT`. Poll RESULT after sending; no blocking request. `C5 INFO` is local bridge state; `C5 REMOTE INFO` requests C5 INFO. Other allowed diagnostics: VERSION MEMORY NETINFO CHANNEL UPTIME CAPS TIME BRIDGE STATUS. Results pages 1–3 via `C5 RESULT 1` etc. Fixed 10.0.0.92:2323, one socket/request, 2-second connection and 6-second total deadline, no retry, 512-byte line and 64 KiB wire limits, 4096 retained payload bytes; explicit truncation. Matching ID and complete frame required, exact PONG required for PING. No raw passthrough, capture, scans, mode changes, or writes. Unauthenticated plaintext local protocol; use only trusted own LAN. Frame complete does not imply semantic success for non-PING. Lab direct polling may contend with C5; stop Lab if testing direct bridge. WiFi must be disconnected before local AP console.

## Web

NETWORK X disconnect; then CONSOLE Enter starts isolated NightHeron AP. On-screen random password + separate session code. Connect Mac/phone to AP; browse displayed local IPv4 address with http://; enter session code. Read-only diagnostics only, single AP client, ten-minute expiry, Enter stops or Backspace stops and exits. Not HTTPS; no LAN/Internet proxy. USB remains available. HTTP stop may wait for a bounded in-flight handler. Not compatible with Lab's old HTTP relay contract; use Lab 0.8.5 USB instead. Market/LoRa/GNSS/BLE remain desktop or reserved, not claimed restored.

## Acceptance

Verify splash and idle, wake, 11-card navigation, terminal/USB, memory and NFC with own tag. Join 2.4 GHz, PING and STATUS C5, verify result, test unreachable timeout and cancel. Disconnect STA; start isolated AP, test token rejection, PING, then stop and verify Wi-Fi off. Confirm free heap after repeated requests and mode transitions. Hardware/ESP32 build not yet verified in authoring environment. Native tests are parser/navigation/terminal tests, not hardware tests.
