# ADV carousel review

The NEON launcher projects existing module and artwork IDs into ten positions. The Lab still has twelve shared IDs. Number keys follow the visible order, with 0 opening the tenth card. S opens Settings, D opens the dictionary, and M, K and G select the mesh, chat and positioning cards respectively.

| Previous card | Disposition and functional boundary |
| --- | --- |
| Terminal | 1. Local and USB command interpreter. Hardware and server commands retain their own guards. |
| ESP32-C5 Bridge | Duplicate terminal. Use `mode 26`, `exit` and `c5 --help`. Remote requests need a reachable compatible C5. |
| NFC | 2. External reader, compatible tag and physical arming for guarded operations. |
| LoRa | 3. Cap-dependent RX, profile and guarded bench transmission. Position tab was already skipped. |
| BLE | 4. Local passive BLE survey only. |
| System | Settings → System. Local runtime metrics, then C5 health and bus pages via arrows. |
| Power | Settings → Power. Battery estimates and physical ECO, normal and charge controls. |
| Bus | System page. Pin map only. No general I2C driver implied. |
| Wi-Fi | 5. Local station controls and survey. C5 results depend on the peer. |
| Console | Settings → Web console. Physical service toggle and read-only network commands. |
| Settings | 6. Preferences retains display, boot and telemetry controls. Back discards unsaved edits. |
| Dictionary | Not a card. D from home, or `dict --browse` / `d --browse` on the device keyboard, opens it. ESC returns to the carousel. USB and CLI4 receive the dictionary listing instead of a failed search. `man c5` and `c5 --help` both resolve to the C5 page. |
| Centinel | System page. Observed peer and heartbeat. Stale data is labelled. |
| Evidence | Settings → Diagnostics. F freezes the RAM journal. Existing LAB EVIDENCE commands remain compatible. |
| NEXUS | Removed planned host screen. Weather remains a command via `4cast --help`, `4cast --host <private-ip>`, `4cast --zip 02129`, `4cast --result`. Needs NEXUS over Wi-Fi. |
| Zigbee/Thread | 7. Compatible C5 image and credentials for signed operations. |
| MeshCore | 8. Separate chat, contacts and radio lifecycle on the LoRa cap. |
| GNSS | 9. Receiver-dependent navigation and waypoint storage. |
| wKYBD | 0. Paired P4, provisioned transport and consent required for operation. |

## Diagnostics

Left/right chooses RAM (default), internal flash or SD. Enter saves the choice in NVS. The 64-event RAM ring always collects numeric fault records. UDP telemetry remains separate. Each persistent destination starts with available RAM history. Pending writes may be lost at power-off or on ring overwrite. The screen reports the last verified sequence and gaps.

- `faults` reads current RAM, `faults --status` reports the destination, and `faults --flash` reads the latest 16 persistent records across boots.
- SD appends up to eight rows per pass to `/night-heron/faults.csv` in boot ID, sequence, boot milliseconds, code, mV, detail order. At 256 KiB, archive the file off-device before reuse. An interrupted append can leave a partial or repeated row. Use boot ID and sequence to identify repeats.
- Writes are foreground operations, at most once per ten seconds while guards allow. A failed write leaves the cursor unchanged. Test SD removal, latency and recovery on hardware. No card is formatted or log erased when switching destinations.

## Review

Run `bash test-native.sh`, both generator checks and the source manifest check in firmware/R03.0. Run the NIGHTFALL ADV workflow on the same commit for both matrix flavors. Physical checks still include splash legibility, every navigation route, persistence across power cycles, missing/full SD, radio contention, wKYBD disconnect and renewed consent.
