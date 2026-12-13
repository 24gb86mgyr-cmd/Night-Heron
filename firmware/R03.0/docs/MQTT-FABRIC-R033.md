# Night Heron R03.3 MQTT FABRIC — host gateway candidate

The ESP32-C5 remains the independent TCP server at 10.0.0.92:2323. The gateway
does not emulate native C5 MQTT or require either device to be flashed.
The host observes the C5 through the existing matched PING frame and publishes
that observation to a real authenticated Mosquitto broker. A separate
read-only subscriber verifies delivery before the Lab reports MQTT VERIFIED.
The host process continues with no browser tab or USB connection.

## Run on macOS

Install Mosquitto if missing: brew install mosquitto
From firmware/R03.0: bash 'lab/sync/Start Fabric.command'
Close the old Lab server first (Ctrl-C in its terminal).
The launcher creates an isolated Python environment and installs pinned Paho
2.1.0 if necessary. Opens the ordinary Lab at http://127.0.0.1:8765/.
Use --no-browser for headless startup. Optional --port and --broker-port
allow avoiding conflicts. Ctrl-C stops the host gateway and its private broker.
Normal Start Lab.command remains supported, with no MQTT dependency.

## Contracts

- nh/v1/c5/observation: retained QoS 1, JSON schema 1, unique gateway boot ID,
  increasing sequence, observation timestamp, state, endpoint, optional RTT.
  This is a host observation, not an authenticated claim by the embedded C5.
- nh/v1/gateway/availability: retained QoS 1 ONLINE/OFFLINE; offline Last Will,
  also published on graceful shutdown. It describes the gateway, not C5.
- 30-second sampling, shared C5 health cache, 65-second maximum age.
- 120 broker-delivered observations in RAM; reset when gateway restarts.
- Local GET /api/mqtt/status exposes current broker delivery and bounded history.
  Never accepts command requests. Browser has no raw TCP or MQTT credentials.
- Broker bound exclusively to 127.0.0.1:18883 by default; random per-run
  publisher/observer passwords, private temp directory, separate write/read ACL.
  No TLS because it is local loopback only. Broker retention is in memory,
  not durable across broker shutdown. No secrets stored in the repository.
- Broker failure is distinct from C5 unreachability; no command replay.
  Legacy USB CLI and TCP bridge are unchanged.

## Acceptance

CI installs Mosquitto and pinned Paho, runs a real loopback broker with
a simulated C5 observation source, checks authenticated publish/subscribe,
late-subscriber retained availability, C5 failure with healthy MQTT,
freshness rejection and graceful offline. No connection to actual C5 in CI.
Mac hardware acceptance requires real C5 PING, closing/reopening Lab,
disconnecting S3, verifying retained observation freshness and no resets.
Do not expose the broker to Dave1 or the internet. A later Orange Pi
deployment needs explicit TLS, credential provisioning, service supervision,
and a stable broker address. Native C5 MQTT requires full C5 source.
