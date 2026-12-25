# Night Heron integrated P4 endpoint

This branch is an integration prototype for one Night Heron system: the
Cardputer ADV is the operator controller and the P4 is the display/compute
endpoint. They remain separate hardware/firmware domains, but are not modeled
as separate products. The current P4 implementation is read-only; there is not
yet an ADV-to-P4 control transport or remote command contract.

## Pin

- ESP-IDF: `v5.5.4`
- `espressif/esp_lvgl_port`: `2.8.0` (pinned for IDF 5.5.4 DSI callback compatibility)
- Espressif upstream: `https://github.com/espressif/esp-dev-kits`
- Upstream revision: `a9e289927c5e8ebdf6fa2a7c729dc743643a28a3`
- Example: `examples/esp32-p4-function-ev-board/examples/esp_brookesia_phone`
- Project: `esp_brookesia_demo` 1.0.1

The upstream Apache 2.0 and CC-BY-SA license files apply to upstream material.
This project contains original Night Heron parser, transport, and UI seams;
it does not vendor upstream sources. Before distributing component-managed
dependencies, inspect their licenses and retain required notices.

## Interfaces

The launcher subscribes only to:

- `night-heron/nexus/watchtower` — `NH-WATCHTOWER-1`
- `night-heron/sentinel/status` — `NH-STATUS-AGGREGATE-1` (existence/reference only)

It has no publish, command, or wildcard subscription path. Broker credentials
and topics are configured as Kconfig values; no secret is committed.
The client requires an `mqtts://` URI and attaches the ESP-IDF full trusted
root certificate bundle. Certificate-chain and hostname verification remain
enabled; a non-TLS URI is rejected, with no plaintext fallback. The broker
certificate must chain to a root in the ESP-IDF bundle.

The P4 account is least-privilege read-only:

```text
user nh-p4-reader
topic read night-heron/nexus/watchtower
topic read night-heron/sentinel/status
```

## System boundary and status semantics

- **ADV / ESP32-S3:** owns local operator input, safety interlocks, LoRa/GNSS,
  NFC, BLE, and its existing network clients. Existing NEXUS calls are separate
  operations: 4CAST makes an on-demand HTTP request to the configured NEXUS
  address on port 8788; health push posts authenticated health; LAN time sends
  a one-shot UDP/NTP query. None is a periodic NEXUS service-health probe.
- **P4 / ESP32-P4 + C6:** intended integrated display/compute endpoint. The
  present code only reads NEXUS WATCHTOWER and SENTINEL aggregate MQTT topics.
  It does not receive ADV commands or control ADV hardware.
- **NEXUS / SENTINEL:** remain the service and remote radio observation
  authorities; the UI does not treat MQTT reachability as either service health
  or a fresh SENTINEL measurement.

The current Cardputer ADV source (`firmware/R03.0/src`) contains no
`SERVICE NOT CONNECTED` or `NEXUS TCP OK` display strings. Its NETWORK footer
reports Wi-Fi and C5 bridge health, while 4CAST reports its own one-shot
request result. Therefore the reported photo mismatch is not confirmed as a
stale status field in this mainline source. The direct NEXUS request and the
P4 WATCHTOWER feed are distinct paths and must not be merged into one “NEXUS
TCP” indicator.

The P4 MQTT client reports broker connectivity separately from the
WATCHTOWER payload. The WATCHTOWER root's `service`, `version`, and `ok`
fields report NEXUS's own status; SENTINEL is shown by its `mesh_tcp`
freshness, or explicitly as aggregate-only when freshness is absent. There is
no direct NEXUS TCP probe in this P4 endpoint. After a disconnect/reconnect,
cached retained data stays labeled as last-known until a valid topic payload
arrives in the current connection.

## State separation

- `status_model.*`: schema validation and parsed model only.
- `mqtt_subscriber.*`: MQTT connection, exact subscriptions, and callbacks.
- `module_model.*`: 12-module integration classification and live status derivation.
- `launcher_ui.*`: presentation of broker, service, payload, and freshness states separately.
- `app_main.cpp`: assembly of the boot path.

## Module port matrix

The states below describe integrated-system readiness, not whether each
feature exists on either individual board.

| Module | State | Current boundary |
|---|---|---|
| NEXUS | PARTIAL | P4 reads WATCHTOWER health; no ADV control path or direct TCP probe |
| SENTINEL | PARTIAL | P4 reads WATCHTOWER/aggregate; aggregate has no freshness |
| MESH | PARTIAL | ADV has local/remote mesh instruments; no unified P4 control |
| TERMINAL | PARTIAL | ADV local terminal; no ADV-to-P4 command path |
| FILES | NOT YET PORTED | No integrated files contract |
| 4CAST | PARTIAL | ADV has on-demand NEXUS client; not surfaced on P4 |
| PULSE | PARTIAL | ADV health push exists; P4 is read-only and has no control path |
| TEXT | PARTIAL | ADV radio text workflow; no unified P4 control |
| NETWORK | PARTIAL | Independent ADV/P4 network paths; no shared link model |
| VISION | BLOCKED | Target camera/BSP and requirements not selected |
| LAB | PARTIAL | ADV-side contract exists; no P4 Lab integration |
| SYSTEM | PARTIAL | Separate board health domains; no unified controller contract |

Unknown schemas and malformed payloads become unavailable. The UI never
synthesizes host temperature, host memory, C5 heap, uptime, or firmware status
that is absent from the existing payload.

## Hardware and target status

This is a build-only candidate, not a hardware-qualified or flashed launcher.
`app_main` initializes the pinned P4 BSP display/touch path and the IDF Wi-Fi
station using the C6-hosted profile. MQTT starts only when Wi-Fi and broker
credentials are configured. The physical display, touch, PSRAM, companion C6,
and end-to-end network path remain unqualified until a bench run. No C5/C6
flash or write command is included.

The user's reported P4 target is a Guition JC4880P443C_I_W / JC-ESP32P4-M3
running Arduino-ESP32 3.3.6 (reported IDF libraries 5.5.0). This repository
build instead targets the ESP32-P4 Function EV Board BSP under ESP-IDF v5.5.4.
Those targets are not interchangeable; this build is not a target-matched
image for the Guition board and must not be flashed to it. The user's reported
successful prior OTA transfers and post-boot observations are not independently
verified by this worktree.

## Build

Run no-flash fixture tests and a pinned Docker build:

```sh
firmware/p4-launcher/build-only.sh
```

The first device verification step is to build and bench-test against the
exact Guition board/BSP, then verify its Wi-Fi/MQTT connection, WATCHTOWER
service state, and SENTINEL freshness. ADV-to-P4 command/control remains a
separate unimplemented boundary; no firmware writes or flashing are part of
this change.
