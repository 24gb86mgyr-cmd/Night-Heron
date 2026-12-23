# NIGHT HERON LAB / R03.0 SYNC

A firmware-aligned standalone browser workstation for Night Heron R03.0 CLI4.

## Start on macOS

Extract the archive. From Terminal:

    cd "$HOME/Downloads/NightHeron-ADV-Unified-R03.0-Sync/lab/sync"
    bash "Start Lab.command"

Use Chrome or Edge at http://127.0.0.1:8765/. Keep Terminal open. Ctrl-C stops the local server. Requires Python 3; no npm installation, credentials, or dependency download is required for the main app. The server binds to loopback only. If port 8765 is occupied, stop the previous Lab server first or run `python3 serve.py 8766` and navigate manually.

Connect the Cardputer USB port using the browser permission picker. Close other serial applications. FLASH takes the port over by itself. The Lab sends `LOCAL VERSION` and checks the Night Heron CLI4 identity before enabling operations. Use a firmware version with the verified LOCAL dispatcher; older versions may not support every command. A USB handshake confirms CLI4 response, not the installed firmware's full hardware functionality.

## FLASH: put a build on the Cardputer over this Mac's USB port

In Chrome or Edge, open **FLASH** and go down the page:

1. **CONNECT BOARD.** The Lab reads the battery if it is connected, lets go of the port, and puts the Cardputer in download mode. No answer: unplug it, hold G0, plug it in, let go of G0, connect again.
2. **SAVE THE INSTALLED APP.** An exact copy goes to `~/NightHeron-Recovery/installed-backups`, where `update-app.sh --restore` also finds it. Without the Lab's server it goes to Downloads.
3. **Choose a build:** one that `build-only.sh` made on this Mac, a saved copy, a published release, a `.bin`, or the `cardputer-adv-candidate` zip from GitHub.
4. **Type GO, then WRITE AND CHECK.** The chip hashes its own flash, and that must match the file.

It follows the rules of `update-app.sh`. Only the app at 0x10000 is written: never the bootloader, the partition table, or the settings. It refuses any chip but an ESP32-S3 with 8 MB, a locked chip, a bootloader or partition table that is not Night Heron's, and a battery at or below 3900 mV. Writing stays off until a copy of what is installed is on the Mac.

If the cable comes out during a write, the app is incomplete but the board is not lost: the G0 steps above always bring the loader back, and the saved copy goes on again.

A saved copy or a local build can contain the Wi-Fi password it was compiled with. `serve.py` gives them to this page on this Mac only.

`flash-core.js` holds the checks, `flasher.js` the page, `serve.py` the local server, and `vendor/` Espressif's esptool-js 0.7.1 (Apache-2.0, unmodified). Tests: `test_flasher.py` uses a simulated chip that Espressif's own esptool also accepts. `test_firmware.py` connects the Lab to the real `main.cpp`. **Neither is a test on hardware. That is still to do.**

## Scope

- Eight firmware instruments in their original order. Firmware artwork reused with web-only background cleanup; no firmware asset or device change.
- Shared USB serial session, bounded transcripts, local log/session download, one command at a time, explicit radio operations, optional status refresh.
- Power/Network/Radio and other instrument status parsing; missing values remain unavailable. The values are timestamped snapshots, not a continuous instrument stream. Individual values on a dashboard may have been sampled at different times. ADC voltage and battery percentage are estimates. CPU/charge-state reporting depends on firmware/hardware support.
- Remote survey collects C5 2.4/5 GHz sequentially, parses paged response data, deduplicates by BSSID and band. Those C5-only buttons remain distinct. On a matching shared contract, SURVEY START uses the firmware merged S3/C5 survey, SURVEY STATUS reports progress, and READ DEVICE SURVEY reads the completed exact table. Use only networks you are authorized to survey. Firmware response limits may truncate results. No credential capture, unrestricted passthrough, or transmit tooling is exposed by this UI. Disconnecting the USB session does not stop a running firmware operation; use the firmware's stop controls if necessary.
- 4CAST page retains existing Charlestown forecast/radar prototype. Public API and image endpoints require internet access; source freshness/error indicators are provided. The browser test did not validate live providers.
- Existing Base44 market, fundamentals, mesh, earth desk, firmware and device functions are linked, not migrated or reimplemented. Existing Base44 access controls still apply. No live Base44 deployment.
- Serial observations remain in local browser memory; exported logs can contain network identifiers or coordinates. Review before sharing. No device data sent to external services by this app. Opening linked external services is separate from the local Lab.

## Files

`index.html`, `style.css`, `app.js`, `dictionary.js`: app shell and firmware-aligned behavior. `dictionary.json`: source registry extracted from R02.9 CommandDictionary.h. `assets/`: firmware artwork derivatives. `4cast.html`: retained standalone weather dashboard. `test_browser.py`: Chromium/Playwright smoke test with synthetic USB streams, not included in normal app runtime.

## Validation

See VALIDATION.txt. Hardware access, actual Web Serial permission/transport, live weather data, target firmware compatibility on the physical board, and Base44 publication require local acceptance. The original hosted application is unchanged.
