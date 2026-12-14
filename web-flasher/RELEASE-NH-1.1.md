# Night Heron 1.1 — R03.5.2 PHOSPHOR

Cardputer ADV / ESP32-S3, 8 MB standalone firmware. **Release candidate; physical acceptance pending.**

- 16-card native carousel with original full-color artwork and distinct neon signs for SENTINEL, Evidence, Zigbee/Thread and NEXUS.
- Larger terminal/WEXP glyphs, 29-column wrapping, 11 visible rows, battery gauge and instrument refinements.
- Guarded metadata-only NFC observations to microSD; Wi-Fi heartbeat RTT, relative RSSI and heap indicators.
- Mesh status is read-only; C5 Zigbee/Thread support is not established and Thread/NEXUS remain unverified or planned. No C5 firmware change.

[Browser installer](https://24gb86mgyr-cmd.github.io/Night-Heron/) · [Previous NH-1.0](https://24gb86mgyr-cmd.github.io/Night-Heron/nh-1.0/) · [Source commit](https://github.com/24gb86mgyr-cmd/Night-Heron/tree/20f1d808de0a8c80f0679632b8a70426617e1f7c) · [Passing build](https://github.com/24gb86mgyr-cmd/Night-Heron/actions/runs/49260072510) · [PHOSPHOR notes](https://github.com/24gb86mgyr-cmd/Night-Heron/blob/20f1d808de0a8c80f0679632b8a70426617e1f7c/firmware/R03.0/docs/PHOSPHOR-R0352.md)

Flash offsets: bootloader 0x0, partitions 0x8000, app 0x10000. Full standalone installation replaces Launcher/partition layout; back up existing flash first. Optional erase destroys flash contents. Verify BUILD or boot banner reports R03.5.2 PHOSPHOR after reboot; the legacy EDGE_VERSION may still report R03.2. Verify the carousel and peripherals separately. SHA256SUMS contains hashes from the exact passing CI build.
