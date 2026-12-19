"""Standalone SENTINEL heartbeat. Only the daemon opens C5 connections."""
import argparse
import collections
import datetime
import json
import os
from pathlib import Path
import re
import secrets
import socket
import statistics
import time

STATE = Path("/run/nh-sentinel-watch/status.json")
INTERVAL = 30
TIMEOUT = 6
WINDOW = 120


def exchange(host, command, port=2323, timeout=TIMEOUT):
    """One request, one socket. Ignore the v7 menu and require the exact frame."""
    if command not in (b"PING", b"STATUS"):
        raise ValueError
    request = secrets.token_hex(4).encode()
    start = time.monotonic()
    deadline = start + timeout
    expected = [b"@C5 BEGIN " + request, b"PONG FROM ESP32-C5", b"@C5 END " + request]
    opened = False
    fields = {}
    total = 0
    pending = bytearray()
    with socket.create_connection((host, port), timeout=timeout) as sock:
        sock.settimeout(max(.001, deadline - time.monotonic()))
        sock.sendall(b"@C5 " + request + b" " + command + b"\n")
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
                line = bytes(line).rstrip(b"\r")
                if len(line) > 1024:
                    raise ValueError
                if not line:
                    continue
                if not opened:
                    if not line.startswith(b"@C5 "):
                        continue
                    if line != expected[0]:
                        raise ValueError
                    opened = True
                elif line == expected[2]:
                    if command == b"STATUS":
                        return radio_fields(fields)
                    if not fields.get(b"PONG"):
                        raise ValueError
                    return round((time.monotonic() - start) * 1000, 1)
                elif command == b"PING":
                    if fields or line != expected[1]:
                        raise ValueError
                    fields[b"PONG"] = True
                else:
                    name, sep, value = line.partition(b": ")
                    if not sep or line.startswith(b"@C5 "):
                        raise ValueError
                    if name in (b"Wi-Fi", b"RSSI", b"Channel", b"Band", b"TCP", b"NEXUS"):
                        if name in fields:
                            raise ValueError
                        fields[name] = value
            if len(pending) > 1024:
                raise ValueError


def ping(host, port=2323, timeout=TIMEOUT):
    return exchange(host, b"PING", port, timeout)


def radio_fields(fields):
    def number(key, low, high):
        value = fields.get(key, b"")
        if re.fullmatch(rb"-?[0-9]{1,3}", value) and low <= int(value) <= high:
            return int(value)
        raise ValueError

    peer = fields.get(b"NEXUS")
    if peer is not None and peer not in (b"UNCONFIGURED", b"WAITING", b"STALE", b"AUTHENTICATED"):
        raise ValueError
    if fields.get(b"Wi-Fi") != b"CONNECTED" or fields.get(b"TCP") != b"2323":
        raise ValueError
    if fields.get(b"Band") not in (b"2.4 GHz", b"5 GHz"):
        raise ValueError
    return dict(rssi_dbm=number(b"RSSI", -127, 0), channel=number(b"Channel", 1, 196),
                band=fields[b"Band"].decode(),
                nexus_reported=peer.decode() if peer else "NOT_REPORTED")


def radio(host):
    return exchange(host, b"STATUS")


def sample(host, probe=None):
    try:
        return (probe or ping)(host), None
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
    now = time.monotonic()
    if now >= data.pop("expires"):
        data["state"] = "STALE"
    if now >= data.pop("radio_expires", 0) or data["state"] != "ONLINE":
        data["radio"] = None
    return data


def show(data):
    print("NEXUS / SENTINEL   {state}   {checked}   RTT {rtt_ms} ms".format(**data))
    print("PONG {passed}/{probes}   Recent {window_passed}/{window}   "
          "Median {median_ms} ms   p95 {p95_ms} ms".format(**data))
    print("Misses in a row {consecutive_misses}   Recoveries {recoveries}   "
          "Last success {last_ok}".format(**data))
    print("C5 STATUS", data.get("radio_checked") or "pending", end="  ")
    if data.get("radio"):
        print("{band}  ch {channel}  {rssi_dbm} dBm  NEXUS reported by C5: {nexus_reported}".format(**data["radio"]))
    else:
        print(data.get("radio_error") or "no fresh report")
    if data["error"]:
        print("Last failure:", data["error"])
    for stamp, state in data["events"][-5:]:
        print(stamp, state)


def utc():
    return datetime.datetime.now(datetime.timezone.utc).isoformat(timespec="seconds")


class Supervisor:
    def __init__(self):
        self.watch = Watch()
        self.history = collections.deque(maxlen=WINDOW)
        self.details = {}

    def cycle(self, host):
        ms, error = sample(host)
        data = self.watch.record(ms, error, utc())
        if error:
            self.details = {}
            self.history.append(dict(at=data["checked"], ms=None, error=error))
        data.update(self.details, history=list(self.history))
        publish(data)
        if error:
            time.sleep(data["next_seconds"])
            return
        # Use the idle gap. Never open overlapping sessions or extend the PING interval.
        deadline = time.monotonic() + INTERVAL
        time.sleep(INTERVAL / 2)
        report, problem = sample(host, radio)
        self.details = dict(radio=report, radio_error=problem, radio_checked=utc(),
                            radio_expires=time.monotonic() + 45)
        self.history.append(dict(at=data["checked"], ms=ms, status_at=self.details["radio_checked"],
                                 radio=report, error=problem))
        data.update(self.details, history=list(self.history))
        publish(data)
        time.sleep(max(0, deadline - time.monotonic()))


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("action", choices=["serve", "status", "json", "watch"])
    args = parser.parse_args()
    if args.action == "serve":
        # Use a numeric address to keep DNS outside the probe deadline.
        host = os.environ["SENTINEL_IPV4"]
        socket.inet_pton(socket.AF_INET, host)
        supervisor = Supervisor()
        while True:
            supervisor.cycle(host)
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
