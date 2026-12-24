# Night Heron P4 launcher

This is a build-only, read-only status launcher for an ESP32-P4 board. It is
not a flash target and does not contain radio writes, BLE commands, or backend
contract changes.

## Pin

- ESP-IDF: `v5.5.4`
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

The P4 account is least-privilege read-only:

```text
user nh-p4-reader
topic read night-heron/nexus/watchtower
topic read night-heron/sentinel/status
```

## State separation

- `status_model.*`: schema validation and parsed model only.
- `mqtt_subscriber.*`: MQTT connection, exact subscriptions, and callbacks.
- `launcher_ui.*`: presentation of unavailable, stale, and available states.
- `app_main.cpp`: assembly of the boot path.

Unknown schemas and malformed payloads become unavailable. The UI never
synthesizes host temperature, host memory, C5 heap, uptime, or firmware status
that is absent from the existing payload.

## Hardware status

This is a build-only candidate, not a hardware-qualified or flashed launcher.
The P4 board BSP/display/touch/PSRAM revision and companion C6/C5 radio
profile are not assumed. `app_main` initializes LVGL and the read-only MQTT
subscriber but does not claim a verified physical DSI panel or C6 network
startup; upstream board/network initialization remains a separate hardware
qualification gate. No C5/C6 flash or write command is included.

## Build

Run no-flash fixture tests and a pinned Docker build:

```sh
firmware/p4-launcher/build-only.sh
```

The C6 profile remains build-only until companion hardware is confirmed.
Physical P4 board revision, display, touch, PSRAM, radio, and C6/C5 profile
configuration remain hardware gates.
