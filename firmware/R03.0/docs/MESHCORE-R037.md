# R03.7 — MeshCore native candidate

Experimental Cardputer ADV firmware, based on R03.5.2. The 17th carousel card (K shortcut) is MESHCORE. It uses a pinned upstream MeshCore library, not a raw LoRa text format. The existing 12 shared CLI4 modules remain unchanged.

- Left/right: status, contacts, inbox. Enter on status: start or stop a 120-second session. Escape: stop and return.
- L while idle: select Boston receive-only or isolated lab profile. Boston 910.525 MHz / BW62.5 / SF7 / CR5; TX and automatic acknowledgments are blocked. Lab 915 MHz / BW500 / SF7 / CR5, 2 dBm, requires separate RF authorization and compatible test peer; it is not the Boston community preset.
- A: physically arm lab TX for at most 90 seconds, 12 frames and 3 seconds aggregate estimated airtime. Valid UTC required. V: advert; P: public channel; D: direct message to selected contact. Enter: queue message. Public channel is not confidential. RF TX does not mean delivery.
- MESH STATUS: local CLI diagnostic. MESH TIME <UTC epoch seconds>: set volatile clock while idle. Identity generated with active Wi-Fi entropy and retained in NVS. Contacts and eight-message inbox are RAM-only. No private key export, repeater forwarding, remote CLI, or automatic startup TX.
- Shared CAP and field-session ownership: no concurrent raw LoRa, NFC, BLE or GNSS. Wi-Fi is quiet during the session and restored afterward when safe.
- No full integration claim: compile, actual radio, packet interoperability, ACK and recovery tests are required. NEXUS integration is not in this candidate.

Upstream: https://github.com/meshcore-dev/MeshCore/tree/0ec908371c9e3e6c9244edff323990cfcf794a88
Messaging reference: https://meshcoreopen.org/docs/messaging/
Build: bash build-only.sh (pinned dependency fetch, native tests, target compile). Do not replace the working release until hardware acceptance.
