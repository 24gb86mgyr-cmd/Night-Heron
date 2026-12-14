# R03.5.2 PHOSPHOR instrument refinement
Base: merged PHOSPHOR R03.5.1, compatibility run 49075637216 passed. Retain all sixteen carousel positions and twelve CLI4 indexes.
- Power: estimated battery percentage, 10-segment icon, low/critical colors, unknown/stale handling, charge, ADC, uptime, CPU clock/load, USB VBUS. No new sensor polling.
- Terminal/WEXP: 1.25x native bitmap glyphs, 29-column wrap and 11 visible rows, fixed cell cursor, distinct neon prompt. Original command routing and keyboard history.
- Wi-Fi: heartbeat RTT beside existing C5 reachability. BLE/LoRa: segmented relative RSSI meters. System: segmented internal heap gauge.
- Grove: signal reference based on current bus mapping, not a bus scan. NFC: retain metadata archive and existing RF guard. Console: remaining read-only session time. Settings: brightness meter. Evidence: journal occupancy. Sentinel: online indicator and last successful heartbeat age.
- Shared neon accents, original art, no canvas. Mesh remains read-only status; Thread support and NEXUS remain unverified/planned. No new radio operations, networking state changes, C5 firmware, storage schema, partitions, or installer changes. 
- New host assertions cover battery validity, meters, countdown rollover and larger terminal wrapping. Physical screen and interoperability acceptance pending.
