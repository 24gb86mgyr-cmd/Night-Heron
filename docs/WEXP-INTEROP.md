# Night Heron WEXP interoperability

Upstream: https://github.com/geo-tp/ESP32-Bit-Pirate/wiki and https://geo-tp.github.io/ESP32-Bit-Pirate/web-tools/web-serial-terminal/.
Existing implementation: https://github.com/24gb86mgyr-cmd/BitPirateC5WirelessExpander/blob/main/docs/PROTOCOL.md.

## Transport boundaries

Preserve Mode 25 (wired) and Mode 26 (wireless) as separate interfaces. The existing C5 v6.7 documented protocol is one-shot framed TCP on port 2323, not Web Serial and not the Base44 NET POST UART contract. Installed firmware must be identified rather than inferred from the repository. Do not reflash C5 solely to add a UI.

For initial compatibility testing, use only PING, VERSION and INFO against the owner's gateway on its isolated LAN. Require matching response identifiers and complete BEGIN/END framing. Use the documented two-second connect timeout, 45-second response deadline and 64 KiB response cap. A completed frame is not evidence of command success. Close other C5 sessions before testing.

## UI acceptance

- Show USB and local gateway transports separately; never display a connected state without a real response.
- Link to the original upstream Web Serial terminal in a separate tab. Close competing USB readers before connecting.
- Local adapter must bind loopback only, validate the requested origin, require explicit local authorization, and expose only an allowlisted diagnostic interface; never create a generic public TCP tunnel.
- Keep the existing C5 service off the public internet. No router port forwarding, public proxy, or credentials in browser code.
- Verify PING, VERSION and INFO on the physical gateway, timeout behavior, disconnect and reconnect, and response attribution before enabling further authorized instrument workflows.

## Status

Documentation only. No Base44 deployment, gateway firmware change, upstream fork, or physical connectivity test performed. The existing protocol documentation records historical hardware validation, not a fresh test of the installed device.

## Addendum: v6.9 Zigbee/Thread diagnostics (experimental)

Two new allowlisted verbs, `ZB STATUS` and `ZB SCAN`, follow the exact transport rules above: same one-shot `@C5 BEGIN/END` framing, same 45-second deadline, same 64 KiB cap, same "do not reflash C5 solely to add a UI" principle — the UI side (`lab/sync/zigbee-thread.html`) works whether or not the C5 side has them, and simply surfaces the firmware's own response either way.

- `src/C5Frame.h`'s `allowedC5()` and `src/BitPirateModes.h`'s `scopedDiagnostic()` gained matching entries so the S3 is willing to frame and dispatch these two verbs. This does not claim the attached C5 understands them.
- The C5 side is implemented, documented and explicitly **not validated on hardware**, in `BitPirateC5WirelessExpander` `experimental/v69/` (see that repo's `docs/EXPERIMENTAL-v6.9-ZIGBEE-THREAD.md`).
- `src/ZbPeer.h` is a new, standalone, read-only status-text parser mirroring `C5Peer.h`'s pattern, for a future passive status header. It is not wired into `main.cpp` or `Navigation.h` by this change — see `docs/ZIGBEE-THREAD-PROPOSAL.md` for what that would require and why it's deferred.
- Correction to the historical record: earlier guidance assumed Zigbee/Thread would need a second chip (ESP32-C6/H2) alongside the C5. That's incorrect — the ESP32-C5 already on this board has its own native IEEE 802.15.4 radio (Zigbee 3.0, Thread 1.4). No second board, no new wiring.
