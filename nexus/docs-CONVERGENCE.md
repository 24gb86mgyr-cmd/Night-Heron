# NH-FABRIC-02 CONVERGENCE — 0.2.0 candidate

Stacked on NH-MESH-01. No C5/S3 firmware or flasher changes. This is a host-side
candidate; hardware acceptance, Orange Pi Zero 3W deployment and RF coexistence
remain open. Do not replace the working firmware simply to run this service.

## One infrastructure, distinct contracts

- NH-MESH v1: framed TCP reply, C5 boot/sequence/uptime in milliseconds.
- NH8T: CENTINEL signed UDP; the existing receiver validates HMAC and writes its
  journal. NEXUS imports the local journal without taking the key or UDP socket.
- BLE HEALTH schema 1: 8-byte little-endian service data, device sequence and
  uptime in seconds. Optional collector, separate process; not authenticated.
- Legacy TCP: exact VERSION identity and PONG required; no fabricated C5 boot
  identity. The observer assigns a separate epoch/sequence.

WATCHTOWER emits NH-OBSERVATION-1 envelopes: configured node, transport,
receipt time, freshness threshold, age, boot/sequence when known, uptime in ms,
explicit provenance and selected data. Observer boot/sequence are distinct.
No merging of boot IDs or replay domains across transports. Node labels are
explicit enrollment, not cryptographic identity. Capability negotiation uses
MESH CAPS and matching-boot MESH STATUS; on a text response, VERSION/PING.
No broad LAN scans, auto-join, network mutations or inferred BLE identity.

As of 0.3.0, the retained topic always carries NH-STATUS-AGGREGATE-1 keyed by
source, including zero or one node. Consumers must migrate from the legacy shape.
New retained QoS1 topic night-heron/nexus/watchtower carries normalized snapshots
(updated approximately every ten seconds while connected). Existing mesh outbox
and job topics are unchanged. This is not a durable all-transport MQTT event log.
Update the broker ACL deliberately before enabling the new topic.

## Lifecycle

Normal run uses independent per-node observation workers, a journal/retention
worker, snapshot worker and optional MQTT worker. Each owns a SQLite connection;
HTTP serves only cached state, never performs a probe or waits on the database.
Worker heartbeat has a bounded age; 503 means a worker has stopped progressing,
not necessarily that a device is offline. A broker outage does not block collection.
The response deadline is configurable via [nexus] response_deadline_s (default 15,
range 1–45 seconds). MQTT drains at most 50 rows of each class per cycle with a
four-second send budget; unacknowledged rows remain durable. Shutdown waits at
most 50 seconds for workers, returning failure on timeout. --once now runs the
same workers for one observation/import/snapshot pass and one bounded MQTT flush.
An unavailable broker leaves the outbox intact; --once returns nonzero if
MQTT is enabled and connection, WATCHTOWER acknowledgement or outbox drain
is incomplete. QoS 1 may redeliver a previously delivered but unacknowledged row.
The service account and versioned installer from PR 16 are retained.

Open http://127.0.0.1:8787/watchtower on NEXUS or via an SSH tunnel. /api/watchtower,
 /status and /healthz expose cached snapshots. Old /status consumers must validate
 the new schema before upgrading; the chronicle counters remain nested in the snapshot.
 Default binding is loopback. No access control is added for private-LAN HTTP;
 retain loopback unless access is deliberately restricted by the operator.

## Optional BLE
Use a separate existing Bleak environment (on the Mac or Linux with BlueZ and
appropriate permissions). Copy/install this package; run from the nexus directory:
    python -m nh_nexus.ble_collector --peer <verified OS peripheral ID> --db <private journal> --duration 120
Use a private journal path and restrict OS permissions. On Linux the observer ID
may differ from macOS. The NEXUS process does not need Bluetooth access.
Add [[ble_journal]] source/path in its TOML for a locally accessible journal.
For a Mac observer, moving the journal safely to NEXUS is an operator step;
do not copy a live WAL database as a single file. Use SQLite backup. Bounded
recent-window import (500 entries) is intended for ongoing collection, not complete
historical backfill. BLE is not in the native mesh or CENTINEL v8 images; preserve
the validated v7.1.1 on a separate node or restore it before BLE qualification.
Do not treat repeated packets, stale data or matching UUID as authenticated identity.

## Acceptance
Run python3 -I -m unittest discover -s nexus/tests -v and the real broker test.
Then test configured legacy and mesh nodes, simultaneous clients, broker outage,
slow C5/healthy HTTP, source-specific retained status, old boot isolation, BLE
collector, journal access permissions, restart and rollback on the actual Orange Pi.
No hardware result is implied.
