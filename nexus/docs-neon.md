# NEON · standalone Pi monitor viewer

Run on a trusted workstation with Python 3.11+, OpenSSH and an existing verified Pi login.
Use the ordinary Pi account with shell access, leaving any restricted gateway key alone.
From the repository root run the following, replacing USER and HOST.

```sh
python3 -IB nexus/tools/neon.py USER@HOST
```

Use the terminal for the SSH prompt. The browser opens after the first snapshot response.
Use --no-open to open the printed local URL yourself. Keep that session URL private.
Ctrl+C stops the local viewer and its SSH session. Pi monitoring continues.
Restart the command after an SSH disconnect. No sudo, firmware writes or Pi install needed.

The viewer binds to a random loopback port and uses one SSH session to read the
installed monitor's JSON every four seconds. No extra C5 sockets or persistent
history. The original heartbeat works without charts. The radio upgrade adds
up to 120 completed cycles. Gaps are missing measurements, not zeroes.
Samples are spaced by observation index, including during backoff.
PONG totals reset on service restart. Latency statistics cover successful probes
in the rolling window. Radio feedback is a C5 self-report over TCP.
STALE refers to the Pi snapshot. UNKNOWN means the workstation cannot establish
current state. Neither establishes that the board has stopped.

This companion uses the standalone service, independently of the full WATCHTOWER
service. Keep a single C5 poller. See docs-sentinel-watch.md for setup and rollback.

Run tests with python3 -IB -m unittest discover -s nexus/tests -p test_neon.py.
The optional browser check uses Playwright with Chromium and synthetic data.
