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
