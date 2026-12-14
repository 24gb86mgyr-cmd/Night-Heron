# R03.6.0 PHOSPHOR — Expedition (experimental)

- Retains R03.5.2 rendering and 12 shared CLI4 slots; dedicated LoRa and GNSS cards. Former local Zigbee/Thread placeholder replaced by GNSS, legacy M shortcut also opens GNSS. G selects GNSS.
- Wi-Fi: verify saved NVS bytes, retry failed writes while connected, shorten boot delay, W resumes a saved profile, N configures another network. Existing brownout guard remains. No credentials in source.
- C5: passive scan recognizes exact SENTINEL service-data UUID and length. Reports observation/age/RSSI independently of TCP, not authenticated identity. Scan is bounded and scheduled while station is off, then existing TCP heartbeat takes over.
- GNSS: one saved home waypoint in NVS, live position, speed/course where available, great-circle distance and true bearing; S saves a fresh fix, Enter starts/stops. No tracking or location transmission by default.
- LoRa: TEXT tab and LORA TEXT/LMSG for 1–56 printable bytes; receiver shows printable packet preview. Uses existing explicit arm and restricted US bench profile, raw P2P only, not MeshCore or Meshtastic. No encryption, delivery acknowledgment or routing. Independent compatible receiver required. Existing hex and status commands retained.
- Visible mode menu hides unavailable modes; aliases added for previously blank dictionary entries. ESP32-C5 BRIDGE display label with WEXP compatibility. NFC retains read/test write but hides metadata archive and fixed emulator from the device UI; old CLI test commands retained for compatibility, no saved tag emulation claim.
- Experimental firmware: compile and on-device validation required; no C5 firmware or partitions changed. Actual mesh integration and Zigbee/Thread stack are not implemented in this commit.


Historical branch note: superseded by R03.7.1 reconciliation. GNSS is appended as card 18; Zigbee/Thread and MeshCore retain cards 15 and 17. G selects GNSS, M selects Zigbee/Thread, K selects MeshCore. Background BLE presence discovery is restricted to Wi-Fi disabled so it cannot delay a scheduled association. Native boot-delay test now checks the actual 6500 ms boundary. Hardware validation remains outstanding.
