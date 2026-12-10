# NIGHT HERON LAB / R03.0 SYNC

A firmware-aligned standalone browser workstation for Night Heron R03.0 CLI4.

## Start on macOS

Extract the archive. From Terminal:

    cd "$HOME/Downloads/NightHeron-ADV-Unified-R03.0-Sync/lab/sync"
    bash "Start Lab.command"

Use Chrome or Edge at http://127.0.0.1:8765/. Keep Terminal open. Ctrl-C stops the local server. Requires Python 3; no npm installation, credentials, or dependency download is required for the main app. The server binds to loopback only. If port 8765 is occupied, stop the previous Lab server first or run `python3 -m http.server 8766 --bind 127.0.0.1` and navigate manually.

Connect the Cardputer USB port using the browser permission picker. Close other serial applications and disconnect before using the firmware flasher. The Lab sends `LOCAL VERSION` and checks the Night Heron CLI4 identity before enabling operations. Use a firmware version with the verified LOCAL dispatcher; older versions may not support every command. A USB handshake confirms CLI4 response, not the installed firmware's full hardware functionality.

## Scope

- 12 firmware instruments in their original order. Firmware artwork reused with web-only background cleanup; no firmware asset or device change.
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

## COEXIST: independent C5 and remembered Wi-Fi

Start Lab.command now launches lab_server.py on 127.0.0.1. A fixed read-only /api/c5/health endpoint performs a framed PING to the existing bridge, with a 3-second deadline, bounded response and shared 20-second cache. Visible browser pages poll approximately every 30 seconds. ONLINE requires matching frame and PONG. UNREACHABLE means a failed Mac-side probe, not proof the C5 is off; UNKNOWN means the local helper is unavailable. The S3 route is separately labeled. No generic proxy, arbitrary target, C5 firmware change, or credentials sent. A plain static server is still usable, without independent health. For a different port use python3 lab_server.py --port 8766.

Wi-Fi configuration is normally one-time. The S3 loads the saved NVS profile and auto-connects when enabled; C reconnects using saved credentials. W changes them. After a brownout, check power and press physical R to acknowledge the hold and resume the saved profile. Do not re-enter a password unless the profile is absent or credentials changed. The default SSID spelling is Dave1; previously saved SSIDs are preserved, not silently renamed. AUTO_WIFI and BROWNOUT_HOLD in NETINFO distinguish preferences from protective hold. Never bypass the brownout detector.
