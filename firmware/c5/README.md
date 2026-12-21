# SENTINEL mesh firmware (ESP32-C5) — v8.0.0-mesh candidate

Native ESP-IDF firmware for the SENTINEL ESP32-C5 that adds its built-in IEEE 802.15.4 radio to Night Heron. One source tree builds three images; you flash one at a time:

| Image | Firmware ID | Radio role |
| :--- | :--- | :--- |
| `wexp` | `v8.0.0-mesh-wexp` | General WEXP bridge (legacy verbs, Wi-Fi scans). No 802.15.4. |
| `zigbee` | `v8.0.1-rc1-mesh-zigbee` | Zigbee coordinator, **unflashed radio-lifecycle candidate** (ESP Zigbee SDK 2.1.1) |
| `thread` | `v8.0.0-mesh-thread` | OpenThread FTD (router/leader capable), native radio, Wi-Fi coexistence |

All three keep the framed TCP service on port 2323 (`@C5 <8 hex> <command>` → `@C5 BEGIN` … `@C5 END`, one request per connection) and add NH-MESH v1 (see `PROTOCOL-MESH.md`). Reading is open on the lab LAN. **Changing a network requires either the local USB/UART console or a signed `MESH X` request.** The 32-byte key is provisioned only over USB and is never reported back.

This is separate from the CENTINEL v8 Arduino candidate in the Night-Heron-SENTINEL repository, which does NEXUS telemetry and leaves Zigbee/Thread out. Each is flashed on its own; they do not run together.

**Status: hardware qualification incomplete.** HERON flashed the earlier `v8.0.0-mesh-zigbee` on the C5 and confirmed framed transport and Zigbee stack initialization; energy scans timed out without records, and formation did not complete. The `v8.0.1-rc1` source candidate is not flashed or radio-qualified. Acceptance gates B–H (real Zigbee and Thread, three-node path, coexistence, recovery, endurance) remain open.

## Build

The SDK is pinned in `sdk.lock`: ESP-IDF v5.5.6 and ESP Zigbee SDK 2.1.1, with the prebuilt ESP32-C5 library taken from that commit rather than from the component registry.

```
cd firmware/c5
```
```
bash tools/fetch-sdk.sh
```
```
. tools/env.sh
```
```
./build.sh
```

`build.sh` builds all three images (or name one: `./build.sh zigbee`) and writes `release/<image>/` with `bootloader.bin`, `partition-table.bin`, `nh-sentinel-<image>.bin`, `manifest.json` and `SHA256SUMS`. Builds are reproducible: CI rebuilds from the pinned SDK and checks the images against the committed `SHA256SUMS` byte for byte. The binaries themselves are CI artifacts (`sentinel-mesh-candidate-unflashed`) and are not committed.

Host tests (no SDK needed): `bash tests/run.sh`.

## Before flashing (every time)

1. **Back up the whole flash** and keep it private. It contains your Wi-Fi credentials. With esptool 5.x:
   ```
   esptool --chip esp32c5 --port /dev/cu.usbmodemXXXX --baud 460800 read-flash 0 ALL ~/CENTINEL-RECOVERY/before-mesh-full.bin
   ```
   Check the file is exactly 8,388,608 bytes, then have the chip confirm it (hashed on-device, takes seconds) and record its hash:
   ```
   esptool --chip esp32c5 --port /dev/cu.usbmodemXXXX --baud 115200 verify-flash 0 ~/CENTINEL-RECOVERY/before-mesh-full.bin
   ```
   If a read stops with `Invalid head of packet` (serial noise), retry at `--baud 115200`; a full read then takes about 13 minutes. Rename any partial file so it cannot be flashed by mistake.
2. **Confirm the chip.** esptool must report `ESP32-C5 (revision v1.x)`, `Detected flash size: 8MB` and `IEEE802.15.4` among the features. These images target revisions v1.0–v1.99 and 8 MB flash; stop if either differs.
3. **Take offsets from the manifest, not from memory.** `release/<image>/manifest.json` lists each file with the offset the build itself produced (`flasher_args.json`): bootloader `0x2000`, partition table `0x8000`, app `0x10000`.

## Flash one image

Use `write-flash` only. **No `erase-flash`.**

```
cd firmware/c5/release/zigbee
```
```
shasum -a 256 -c SHA256SUMS
```
```
esptool --chip esp32c5 --port /dev/cu.usbmodemXXXX --baud 460800 write-flash 0x2000 bootloader.bin 0x8000 partition-table.bin 0x10000 nh-sentinel-zigbee.bin
```

Partition layout (`partitions.csv`): the legacy `nvs` (0x9000) is kept and never opened; `factory` app at 0x10000 (3 MB); `nhcfg` (settings and key) at 0x310000; `zbstore` (Zigbee network) at 0x320000; `otstore` (Thread dataset) at 0x360000; `coredump` at 0x380000. On the first boot of this layout only, the firmware formats `zbstore`/`otstore` if they do not read as NVS (leftover bytes from the previous layout), then records a marker in `nhcfg`. After that it never erases them on its own. Switching between the Zigbee and Thread images keeps each stack's storage in its own partition.

**Recovery** (back to exactly what you had):
```
esptool --chip esp32c5 --port /dev/cu.usbmodemXXXX --baud 460800 write-flash 0 ~/CENTINEL-RECOVERY/before-mesh-full.bin
```
If the board does not enter the bootloader, hold BOOT while plugging in USB. There is no OTA path in this firmware and none is claimed.

## Provision (USB serial console, 115200)

The console answers on both USB-Serial-JTAG and UART0 at the `nh>` prompt. `HELP` lists everything.

```
WIFI SET <ssid> <password>
IP STATIC 10.0.0.92 10.0.0.1 255.255.255.0      (or IP DHCP)
KEY GEN                                          shows the key ONCE, plus its fingerprint
REBOOT
```

Then on the Cardputer's **USB** console (never typed on its keyboard; the keyboard path refuses it): `ZT KEY SET <the 64 hex digits>`. Compare `ZT KEY STATUS` on the Cardputer with `KEY STATUS` on the C5: the fingerprints must match. `KEY SET <hex>` imports an existing key instead of generating one.

Thread only: `TH DATASET SET <hex>` stores an operational dataset (`dataset active -x` from an OpenThread CLI or border router). It prints the network name, channel and PANs, never the key. `TH DATASET CLEAR` leaves and erases it.

Local console commands bypass signing on purpose. Physical access is the authority: `ZB FORM 15`, `ZB PERMIT 60`, `ZB CLOSE`, `ZB LEAVE`, `TH FORM 15`, `TH JOIN`, `TH LEAVE` and the rest of the mutation list in `PROTOCOL-MESH.md`.

## Using it

- **Cardputer (PHOSPHOR R03.8.0):** carousel card 15 (`M`), ZIGBEE/THREAD. Status, scans, inventories, device detail and confirmed operations. CLI: `C5 MESH CAPS` then `C5 RESULT`; `ZT STATUS`; `ZT HELP`.
- **Lab:** `lab/sync/zigbee-thread.html` over Web Serial through the Cardputer. Operations still need ENTER on the Cardputer.
- **NEXUS:** `nexus/` collects read-only observations into CHRONICLE and MQTT.
- **Host:** `python3 tools/nh_mesh.py --host 10.0.0.92 caps`; signed operations need `--key-file` (mode 600).

## Radio-lifecycle candidate (Zigbee)

The original bench observed `zb.energy` TIMEOUT with zero records, a subsequent scan submission returning `0x0003` (SDK 2.1.1 `EZB_ERR_INV_STATE`), and `zb.form` TIMEOUT with `zb.state.net=forming`. The first cause of missing radio callbacks is not established.

The RC1 changes retain an SDK scan/form token after the host job ends, until its real completion signal arrives. No time-based release, automatic retry, key change, network erase or self-reboot occurs. Scan/formation actions return BUSY while completion is pending; status and framed transport remain available. SDK request submission, first result and terminal/late completion are logged to USB serial. BDB channel setters are checked and FORM restricts both masks to the explicitly requested channel. ED results must be real, distinct channels 11–26: 16 = OK, 1–15 = PARTIAL, zero on SDK completion = RADIO_FAULT. An active scan with zero beacons may legitimately complete OK.

Candidate acceptance (after backup, successful pinned SDK build and artifact verification):

1. From a fresh boot, run `python3 tools/nh_mesh.py --host 10.0.0.92 status`; record boot ID, firmware ID and Wi-Fi channel. Capture C5 USB serial logs.
2. Run `python3 tools/nh_mesh.py --host 10.0.0.92 run ZB ENERGY`. Require `done / OK` and sixteen unique, genuine `zb.ed` records; no synthetic rows.
3. If ENERGY times out, collect the full job, fresh status and USB logs. Confirm subsequent actions report BUSY if the SDK is still pending; do not queue repeated scans. Allow a late callback to reconcile, or perform an intentional normal reboot if none arrives. Repeat the fresh-boot test independently on an owned 2.4 GHz Wi-Fi network and the existing 5 GHz network to isolate coexistence. Do not erase NVS.
4. Only on the authorized test network and when `net=none`, test FORM with explicit physical confirmation; require returned `zb.formed`, `net=formed`, requested channel and closed joining. If it times out while forming, capture logs and status; do not retry automatically.
5. Flash the independently built Thread image after restoring/recording the baseline. Verify `th.energy` results, attachment to the owned test dataset, peer reachability, cancellation/reboot recovery and no unexpected Wi-Fi regressions.

This is a diagnostic and lifecycle candidate, not proof that the SDK/RF fault has been fixed. A new build changes source digests: the committed release manifests remain the baseline until CI generates and verifies updated hashes. Keep hardware-qualification flags false until HERON confirms the measured results.

## Bench run order (one qualification pass; record every result, failures included)

1. Baseline: current firmware identity; 20× `PING`, `VERSION`, `INFO` over TCP; USB recovery confirmed from the backup.
2. Flash `zigbee`. Console: `VERSION`, `KEY GEN`, Wi-Fi. TCP: `MESH CAPS`, `MESH STATUS`. Then `ZB FORM 15` (console), `MESH START ZB SCAN`, `ZB PERMIT 60`, pair one owned device, `MESH ZB DEVICES`, interview, Basic read, On/Off with read-back, `REPORT` setup and an arriving report (gate B).
3. Cardputer R03.8.0: the same through card 15 and through `ZT DO` + ENTER; Lab page; NEXUS ingests the same `boot`/`seq` (gate D).
4. During step 2's activity: at least 120 framed `PING`s from a host (`tools/nh_mesh.py ping-series`) and compare p50/p95 with the baseline (gate E).
5. Recovery: drop Wi-Fi, cancel a running scan, reboot the C5, confirm a stale job token is refused and nothing hangs; `ZB LEAVE` (gate F).
6. Flash `thread` and repeat steps 2–5 with `TH FORM` or a stored dataset, `MESH START TH SCAN`, `TH PING` to a peer, and the UDP echo service (gate C).
7. Flash `wexp` and repeat the baseline. Then restore the original backup if CENTINEL v8 or v7.1.1 is the working image.
