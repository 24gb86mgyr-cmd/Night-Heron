"""Standalone v7 SENTINEL heartbeat. Only the daemon opens C5 connections."""
import argparse
import collections
import datetime
import json
import os
from pathlib import Path
import secrets
import socket
import statistics
import time

STATE = Path("/run/nh-sentinel-watch/status.json")
INTERVAL = 30
TIMEOUT = 6
WINDOW = 120


def ping(host, port=2323, timeout=TIMEOUT):
    """One request, one socket. Ignore the v7 menu and require the exact frame."""
    request = secrets.token_hex(4).encode()
    start = time.monotonic()
    deadline = start + timeout
    expected = [b"@C5 BEGIN " + request, b"PONG FROM ESP32-C5", b"@C5 END " + request]
    index = total = 0
    pending = bytearray()
    with socket.create_connection((host, port), timeout=timeout) as sock:
        sock.settimeout(max(.001, deadline - time.monotonic()))
        sock.sendall(b"@C5 " + request + b" PING\n")
        while True:
            remaining = deadline - time.monotonic()
            if remaining <= 0:
                raise TimeoutError
            sock.settimeout(remaining)
            chunk = sock.recv(2048)
            if not chunk:
                raise EOFError
            total += len(chunk)
            if total > 32768:
                raise ValueError
            pending.extend(chunk)
            while b"\n" in pending:
                line, _, pending = pending.partition(b"\n")
                line = line.rstrip(b"\r")
                if len(line) > 1024:
                    raise ValueError
                if not line or (index == 0 and not line.startswith(b"@C5 ")):
                    continue
                if line != expected[index]:
                    raise ValueError
                index += 1
                if index == len(expected):
                    return round((time.monotonic() - start) * 1000, 1)
            if len(pending) > 1024:
                raise ValueError


def sample(host):
    try:
        return ping(host), None
    except TimeoutError:
        reason = "timeout"
    except EOFError:
        reason = "early close"
    except ValueError:
        reason = "invalid frame"
    except OSError:
        reason = "transport error"
    return None, reason


class Watch:
    def __init__(self):
        self.results = collections.deque(maxlen=WINDOW)
        self.events = collections.deque(maxlen=12)
        self.count = self.passed = self.misses = self.recoveries = 0
        self.last_ok = None
        self.state = "STARTING"

    def record(self, ms, error, now):
        self.results.append(ms)
        self.count += 1
        if ms is None:
            self.misses += 1
        else:
            self.passed += 1
            self.last_ok = now
            self.misses = 0
        state = "ONLINE" if not self.misses else "DEGRADED" if self.misses < 3 else "UNREACHABLE"
        if state != self.state:
            if self.state == "UNREACHABLE" and state == "ONLINE":
                self.recoveries += 1
            self.events.append([now, state])
            self.state = state
        good = sorted(x for x in self.results if x is not None)
        pause = min(120, INTERVAL * 2 ** min(2, max(0, self.misses - 2)))
        return dict(state=state, checked=now, last_ok=self.last_ok, error=error,
                    rtt_ms=ms, probes=self.count, passed=self.passed,
                    consecutive_misses=self.misses, recoveries=self.recoveries,
                    window=len(self.results), window_passed=len(good),
                    median_ms=statistics.median(good) if good else None,
                    p95_ms=good[(95 * len(good) - 1) // 100] if good else None,
                    events=list(self.events), next_seconds=pause,
                    expires=time.monotonic() + pause + TIMEOUT + 10)


def publish(data, path=STATE):
    tmp = path.with_suffix(".new")
    tmp.write_text(json.dumps(data) + "\n")
    os.replace(tmp, path)


def snapshot(path=STATE):
    data = json.loads(path.read_text())
    if time.monotonic() >= data.pop("expires"):
        data["state"] = "STALE"
    return data


def show(data):
    print("NEXUS / SENTINEL   {state}   {checked}   RTT {rtt_ms} ms".format(**data))
    print("PONG {passed}/{probes}   Recent {window_passed}/{window}   "
          "Median {median_ms} ms   p95 {p95_ms} ms".format(**data))
    print("Misses in a row {consecutive_misses}   Recoveries {recoveries}   "
          "Last success {last_ok}".format(**data))
    if data["error"]:
        print("Last failure:", data["error"])
    for stamp, state in data["events"][-5:]:
        print(stamp, state)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("action", choices=["serve", "status", "json", "watch"])
    args = parser.parse_args()
    if args.action == "serve":
        # Use a numeric address to keep DNS outside the probe deadline.
        host = os.environ["SENTINEL_IPV4"]
        socket.inet_pton(socket.AF_INET, host)
        watch = Watch()
        while True:
            result = sample(host)
            now = datetime.datetime.now(datetime.timezone.utc).isoformat(timespec="seconds")
            data = watch.record(*result, now)
            publish(data)
            time.sleep(data["next_seconds"])
    while True:
        try:
            data = snapshot()
        except (OSError, ValueError, KeyError):
            raise SystemExit("No valid snapshot. Check systemctl status nh-sentinel-watch")
        if args.action == "json":
            print(json.dumps(data))
        else:
            if args.action == "watch":
                print("\033[2J\033[H", end="")
            show(data)
        if args.action != "watch":
            return
        time.sleep(2)


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        pass
