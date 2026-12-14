# R03.5.1 PHOSPHOR candidate
Physical feedback: existing 8/10, stability 9/10, aesthetics 4/10, new functionality 2/10. Wi-Fi panel observed C5 disappearance and recovery without operator refresh. Preserve network/heartbeat loop and C5 v7.1.1.
- Original twelve full-color artwork assets restored; four distinct neon signs for SENTINEL, EVIDENCE, ZIGBEE/THREAD and NEXUS. Black field, luminous accents, 16-card indicator. M shortcut selects mesh card, Enter opens. Original 12 CLI4 indexes unchanged.
- Mesh: left/right switches Zigbee observation and Thread capability page; R explicitly requests existing ZB STATUS. Current C5 support not established. Thread commissioning, H2 and NEXUS remain unavailable, not simulated.
- NFC: after a completed identified read, S saves a new metadata-only observation in /night-heron on microSD. Readback comparison before success. No UID, raw sectors, keys, or emulation file. Original Type 2 test emulator unchanged. MIFARE Classic emulation not supported by ST25R3916.
- SD shares HSPI with CAP, CS12 for SD and CS5 for LoRa; no background access, explicit save with guard. Check SD and LoRa before and after use on hardware. FAT-compatible card required. No erase/format.
- No C5 or network implementation changes. Build and physical acceptance pending. Use app-only installer only after layout and recovery checks pass.
