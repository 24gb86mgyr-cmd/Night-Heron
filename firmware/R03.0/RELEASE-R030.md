# Night Heron R03.0 Sync — source candidate

Base: R02.9 Refinement source archive (not claimed to be hardware-accepted).
The paired Lab is included at `lab/sync/`. No C5 reflash, SD access, changes to
NVS layout, partition layout, original boot art, original carousel art, or
radio/GNSS driver behavior. The existing application-only recovery path remains.

## Shared contract

`contract/lab.json` defines 12 module IDs/names/order, palette, CLI4 protocol and
survey data contract. `tools/generate-lab-contract.py` generates the C++ header,
Lab JS/JSON and CSS from that file; `--check` verifies generated files. The
fingerprint identifies the interface contract, not the binary's authenticity or
hardware validation. Lab verifies the fingerprint and all 12 module records at
USB connection; old CLI4 devices retain legacy operations but the new merged
survey and device-view controls remain disabled if the contract is not matched.

Firmware UI uses the Lab palette (with pure-black artwork surrounds), consistent
instrument titles, compact metric cards for Power and Wi-Fi, and green/violet
terminal/headers. Original startup and carousel pixels unchanged. 240x135 LCD
layout is not a pixel-for-pixel copy of the desktop three-column layout.

New commands (prefix LOCAL over USB):
- LAB CONTRACT: identity, protocol, display geometry, module registry.
- LAB STATUS: selected module, current physical view and instrument busy state.
- SURVEY START: same gated passive survey as physical Enter in Wi-Fi.
- SURVEY STATUS: generation, row count, progress, observed/clipped indicators,
  state, age since scan start.
- SURVEY PAGE 1..4: completed snapshot rows, max 8 per page, max 32 total.
- SURVEY CANCEL: stop an active survey.

Rows: `AP|source|bssid|rssi|channel|security|ssid_hex` (SSID byte string encoded
as hex to avoid delimiter and prompt injection). Lab checks generation/count
on every page; rejects inconsistent snapshots; preserves source and partial
status. Scan output may be incomplete if the C5 or local Wi-Fi is unavailable.
Existing C5-only collection is separate. Survey data stays local to the device
and browser until explicitly exported. Use only authorized surveys. The Lab
can open the current selected Cardputer module, but never silently starts an
instrument or changes its settings. Physical controls and safeguards retained.

## Build and acceptance

Extract archive; run `bash build-only.sh` in the source root with the existing
Mac PlatformIO environment (`NH_PYTHON` override supported). Close serial clients,
enter G0 download mode, run `bash flash.command` only after successful build.
The known-good R02.7 rollback binary is required for write authorization; no
full-chip erase or partition changes. Reopen the paired Lab after normal boot:
`bash 'lab/sync/Start Lab.command'`. Use Chrome/Edge at localhost:8765.

Check actual USB VERSION / LAB CONTRACT, all 12 module names, Power pages,
NFC physical authorization, GNSS acquisition, LoRa receive with compatible
transmitter, Wi-Fi auto-connect, merged scan (start, poll, read), cancellation,
and existing 4CAST. These are hardware acceptance criteria, not completed tests.

Desktop-only weather/market/fundamentals/mesh/firmware services stay linked to
existing hosted interfaces. Base44 remains unchanged. No full Meshtastic mesh
stack, physical radio reception guarantee, SD fix or remote flash capability.
