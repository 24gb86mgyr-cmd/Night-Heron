# NEXUS 0.3.1 — Orange Pi services for SENTINEL

**CONVERGENCE candidate:** [NH-FABRIC-02 implementation and acceptance](docs-CONVERGENCE.md). The normal service now has independent workers and a read-only WATCHTOWER. The descriptions below retain the PR16 baseline contract; see the convergence notes for changed status shape and lifecycle.

NEXUS runs on the Orange Pi Zero 3W independently of the Cardputer and the Mac. It is one supervised Python process (systemd) with four parts:

| Part | What it does |
| :--- | :--- |
| FABRIC | Framed `@C5` requests to each SENTINEL, one session per C5 at a time, bounded backoff. **Read-only:** it refuses `MESH X`, mutations and console verbs. |
| OBSERVER | Every `poll_seconds` (≥ 30): `MESH CAPS` + `MESH STATUS`. Optional scheduled read-only jobs (≥ 600 s), skipped when the C5 runs a different image. Failures are stored as transport events, never as "nothing found". |
| CHRONICLE | SQLite in WAL mode at `/var/lib/night-heron/chronicle.sqlite`. Unique `(source, boot_id, sequence)`; wall-clock receipt time kept apart from C5 uptime; schema migrations; retention; backup; sanitized export and restore. |
| MQTT | Publishes CHRONICLE's outbox. A row is marked sent only after the broker acknowledges it. |

It also imports CENTINEL v8 signed telemetry by reading the SENTINEL repository's `receiver.py` journal read-only. The receiver keeps its own process, UDP port and key. NEXUS never listens on 5515 and never holds the telemetry key.

NEON (the dashboard, v0.3.1) was not available to this work and is **not** replaced. Point it, or any read-only consumer, at the MQTT topics below or at `GET /status`.

## Upgrade note: 0.3.1

After a backward clock adjustment, WATCHTOWER uses the order in which NH-MESH records
were stored to select the current boot and status. ATLAS excludes future-dated samples
from its historical window and resumes showing fresh status when new samples arrive.
The original receipt timestamps remain in CHRONICLE. No database migration is needed.

## Upgrade note: 0.3.0

**Breaking retained payload change:** `night-heron/sentinel/status` always uses
`NH-STATUS-AGGREGATE-1` with a `nodes` mapping (including zero or one node).
Update NEON and other legacy single-source consumers before deployment. QoS 1
may deliver duplicates after an acknowledgement timeout; retain deduplication.
`run --once` returns nonzero if MQTT is enabled and its bounded publication
pass cannot connect, acknowledge WATCHTOWER, or empty the pending outbox.
Normal supervised operation continues collecting during broker outages.

## Topics

| Topic | QoS | Retained | Payload |
| :--- | :--- | :--- | :--- |
| `night-heron/sentinel/status` | 1 | yes | latest caps/status/state per source, no secrets |
| `night-heron/sentinel/mesh/observations` | 1 | no | one NH-MESH reply: `source, boot_id, sequence, received_at, mcu_uptime_ms, command, op, ok, code, records` |
| `night-heron/sentinel/mesh/jobs` | 1 | no | job state changes: `source, token, op, state, code, records` |
| `night-heron/nexus/status` | 1 | yes + LWT | `online` / `offline` with version |

Consumers deduplicate QoS 1 redelivery with `(source, boot_id, sequence)` or `(source, token, state)`. NEXUS subscribes to nothing; there is no command channel. Broker examples: `mosquitto/nexus.conf.example` (loopback listener, no anonymous access) and `mosquitto/night-heron.acl.example` (NEXUS writes only its four topics; `neon-reader` reads only).

## Install (on the Orange Pi, as root)

Python 3.11+ (Debian 12 / Armbian bookworm ships 3.11).

```
git clone https://github.com/24gb86mgyr-cmd/Night-Heron.git
```
```
sudo bash Night-Heron/nexus/install.sh
```

The installer lists existing NEON/receiver/broker units first and refuses to overwrite a unit file it did not install, an existing config, or an existing version directory. It creates the `nightheron` system account, installs to `/opt/night-heron/nexus/<version>` (root-owned, read-only to the service) with a venv pinned by hash (`requirements.lock`), and keeps state in `/var/lib/night-heron` and config in `/etc/night-heron/nexus.toml` (from `config/nexus.example.toml`). It backs up an existing CHRONICLE, runs migrations, and moves the `current`/`previous` symlinks. It does not start anything unless you pass `--start`.

Edit `/etc/night-heron/nexus.toml` (SENTINEL address; MQTT and CENTINEL are off until you enable them), then:

```
sudo systemctl enable --now night-heron-nexus
```
```
systemctl status night-heron-nexus
```
```
journalctl -u night-heron-nexus -n 50
```
```
curl -s http://127.0.0.1:8787/healthz
```

Restart NEXUS and confirm the observation count in `/healthz` did not drop. That is the spec's "observations survive restart" check.

## Operate

```
cd /opt/night-heron/nexus/current
```
```
sudo -u nightheron venv/bin/python -s -m nh_nexus --config /etc/night-heron/nexus.toml status
```
```
sudo -u nightheron venv/bin/python -s -m nh_nexus --config /etc/night-heron/nexus.toml export /var/lib/night-heron/export.jsonl
```
```
sudo -u nightheron venv/bin/python -s -m nh_nexus --config /etc/night-heron/nexus.toml restore /var/lib/night-heron/export.jsonl
```

The export is JSON lines with a schema header. Secret-named string fields are dropped (defence in depth; NH-MESH records carry none). Restore is idempotent: existing rows win, and restored rows are not re-published.

Rollback: `sudo bash Night-Heron/nexus/rollback.sh` points `current` back at the previous version and restarts. Migrations are additive, so the older version runs on the newer database. The installer's `chronicle-before-<version>-*.sqlite` snapshot restores the data too if needed.

## Test

```
python3 -I -m unittest discover -s nexus/tests -v
```

`test_broker.py` runs against a real Mosquitto with the shipped ACL file when `mosquitto` and `paho-mqtt` are installed, and is skipped otherwise. CI installs both.

## Status

Tested here against a fake SENTINEL and a real Mosquitto. Not yet deployed to the Orange Pi; acceptance gate D (three-node path) and G (24 h endurance) remain open.

## ATLAS continuity console

Open /atlas on the same loopback listener as WATCHTOWER. With the default port, run
`ssh -N -L 127.0.0.1:18787:127.0.0.1:8787 user@pi-host` on your laptop and visit
http://127.0.0.1:18787/atlas while connected. Substitute your Pi account and host.
The Pi keeps recording through its existing observer when you close the tunnel.

The local /api/atlas view uses only cached evidence. Each of 96 bins covers 15 minutes
ending at the history timestamp. Green means at least one successful framed status,
amber means a failed status or recorded CAPS/STATUS transport error, and violet marks
a change between observed boot IDs. Gray indicates no matching records. A colored
bin does not establish uninterrupted uptime. Boot changes do not identify a reset cause.

History recomputes every 30 seconds from at most 8192 rows per source per table.
Partial windows are flagged. A recovery requires a later successful status. Closed
gaps count adjacent successful replies separated by more than the configured
freshness threshold. Current status uses WATCHTOWER's latest boot and age checks.
A degraded service or history older than 90 seconds takes precedence over a fresh label.
No new polling, radio commands, MQTT publication or database migration is involved.
