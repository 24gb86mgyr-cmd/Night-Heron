# SENTINEL v7 heartbeat on NEXUS

Use this standalone monitor on a minimal Pi with a legacy C5 that answers framed
PING but lacks NH-MESH. It does not depend on SSH gateway files, MQTT or a database.
It opens no listening socket. It measures application reachability over plaintext
TCP/2323. A matching PONG does not authenticate the board. Use a trusted LAN.
Only one poller should own this C5. Stop any interactive bench run first.
The installer refuses an active night-heron-nexus service. Stop this monitor
before switching to full NEXUS. It does not coordinate independent Cardputer
sessions. A busy peer can also cause a miss.

## Install on the Pi

Use a reviewed checkout and supply the C5's private IPv4 address. From the
repository root on a systemd host with Python 3.11+ run the following.

```sh
python3 -IB -m unittest discover -s nexus/tests -p test_sentinel_watch.py -v
sudo bash nexus/tools/install-sentinel-watch.sh C5_IPV4
```

Replace C5_IPV4 with the address. The installer creates a root-owned program
directory, environment file and service. It enables startup at boot and waits
for the first snapshot. A DEGRADED snapshot means the monitor started but the
board did not answer correctly. No existing installation is overwritten.

## Observe

```sh
systemctl is-enabled nh-sentinel-watch
systemctl is-active nh-sentinel-watch
python3 -IB /usr/local/lib/nh-sentinel-watch/sentinel_watch.py watch
```

Ctrl+C closes the viewer only. Use status for one summary or json for a
machine-readable snapshot. After disconnecting and reconnecting SSH, verify
that probes advanced and last_ok is recent. Timestamps use UTC. Test concurrent
Cardputer access before assuming unattended coexistence. After a planned
reboot check that probes start again.

A fresh socket sends only PING with a random eight-hex request ID. Each
exchange has a six-second budget, a 32 KiB total limit and a 1 KiB line limit.
The monitor waits 30 seconds after each success. One or two failures mean
DEGRADED. The third means UNREACHABLE and starts 60 s backoff, rising to
120 s. The next valid PONG restores ONLINE. A delayed monitor shows STALE
after its scheduled wait plus 16 seconds. Recovery counts require an
UNREACHABLE to ONLINE transition. Median and nearest-rank p95 use successes
among the last 120 attempts. The last 12 transitions and counters live in
memory and /run, reset on service restart and exclude network identifiers.
Normal polling does not write application logs to the SD card. OS service
events may reach the journal.

## Stop or uninstall

```sh
sudo systemctl disable --now nh-sentinel-watch.service
sudo rm -f /etc/systemd/system/nh-sentinel-watch.service /etc/nh-sentinel-watch.conf /usr/local/lib/nh-sentinel-watch/sentinel_watch.py
sudo rmdir /usr/local/lib/nh-sentinel-watch
sudo systemctl daemon-reload
```

This leaves the SSH gateway, existing NEXUS installation and firmware alone.
