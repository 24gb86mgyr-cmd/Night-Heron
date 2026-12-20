#!/usr/bin/env python3
"""Night Heron NH-MESH host client (bench tool and NEXUS FABRIC library).

Speaks the WEXP one-shot framing to SENTINEL on TCP 2323:

    nh_mesh.py --host 10.0.0.92 caps
    nh_mesh.py --host 10.0.0.92 status
    nh_mesh.py --host 10.0.0.92 run ZB SCAN            # start + poll + page
    nh_mesh.py --host 10.0.0.92 raw "ZB STATUS"
    nh_mesh.py --host 10.0.0.92 --key-file ~/.nh/mesh.key do ZB PERMIT 60
    nh_mesh.py --host 10.0.0.92 ping-series 120         # coexistence gate E

Mutations ("do") are signed with HMAC-SHA256 over the C5's current boot id
and a counter above the C5's last accepted counter (both read from MESH CAPS).
The key file holds 64 hex digits and must not be world-readable.

Exit status is 0 only when the frame is complete *and* the operation reported
ok; a complete frame alone is not success.
"""
from __future__ import annotations

import argparse
import hashlib
import hmac
import json
import math
import os
import re
import secrets
import socket
import stat
import sys
import time
from dataclasses import dataclass, field

CMD_MAX = 115
FRAME_LIMIT = 65536
CONNECT_TIMEOUT = 2.0
RESPONSE_DEADLINE = 45.0
JOB_MAX_RECORDS = 48
JOB_PAGE_RECORDS = 8
JOB_TOKEN = re.compile(r"[0-9a-fA-F]{8}-[1-9][0-9]{0,9}\Z")


class FrameError(Exception):
    pass


def canonical(op: str) -> str:
    return " ".join(op.upper().split())


def mac16(key: bytes, boot: str, ctr: int, op: str) -> str:
    msg = f"NHM1|{boot.lower()}|{ctr}|{canonical(op)}".encode()
    return hmac.new(key, msg, hashlib.sha256).hexdigest()[:16]


def parse_records(lines: list[str]) -> list[dict]:
    out = []
    for line in lines:
        if line.startswith("{") and line.endswith("}"):
            try:
                out.append(json.loads(line))
            except json.JSONDecodeError:
                out.append({"t": "malformed", "raw": line})
    return out


@dataclass
class Reply:
    id: str
    lines: list[str]
    elapsed_ms: float
    records: list[dict] = field(default_factory=list)

    @property
    def header(self) -> dict | None:
        return self.records[0] if self.records and self.records[0].get("t") == "hdr" else None

    @property
    def ok(self) -> bool:
        h = self.header
        return bool(h and h.get("ok") is True)


def request(host: str, command: str, port: int = 2323, deadline: float = RESPONSE_DEADLINE) -> Reply:
    if not command or len(command) > CMD_MAX or any(ord(c) < 32 or ord(c) > 126 for c in command):
        raise ValueError("command must be 1-115 printable ASCII characters")
    if not math.isfinite(deadline) or deadline <= 0:
        raise ValueError("deadline must be finite and positive")
    rid = secrets.token_hex(4)
    t0 = time.monotonic()
    with socket.create_connection((host, port), timeout=min(CONNECT_TIMEOUT, deadline)) as s:
        def remaining():
            left = deadline - (time.monotonic() - t0)
            if left <= 0:
                raise FrameError("response deadline exceeded")
            return left
        s.settimeout(remaining())
        s.sendall(f"@C5 {rid} {command}\n".encode())
        buf = b""
        begin, end = f"@C5 BEGIN {rid}", f"@C5 END {rid}"
        while True:
            s.settimeout(remaining())
            chunk = s.recv(4096)
            if not chunk:
                raise FrameError("connection closed before END")
            buf += chunk
            if len(buf) > FRAME_LIMIT:
                raise FrameError("frame exceeds 64 KiB")
            if (end + "\n").encode() in buf:
                break
        # The server closes after a one-shot frame; drain briefly so a forged
        # extra END line (which a correct server can never emit) is detected.
        drain_until = min(t0 + deadline, time.monotonic() + 0.3)
        try:
            while len(buf) <= FRAME_LIMIT and time.monotonic() < drain_until:
                s.settimeout(max(0.001, drain_until - time.monotonic()))
                chunk = s.recv(4096)
                if not chunk:
                    break
                buf += chunk
        except (socket.timeout, OSError):
            pass
    if len(buf) > FRAME_LIMIT:
        raise FrameError("frame exceeds 64 KiB")
    text = buf.decode("ascii", "replace")
    lines = [l.rstrip("\r") for l in text.split("\n")]
    if lines.count(begin) != 1 or lines.count(end) != 1:
        raise FrameError("BEGIN/END markers not unique")
    try:
        b = lines.index(begin)
        e = lines.index(end, b + 1)
    except ValueError as exc:
        raise FrameError("BEGIN/END correlation failed") from exc
    body = lines[b + 1:e]
    if any(l.startswith("@C5 ") for l in body):
        raise FrameError("unexpected marker inside frame")
    r = Reply(rid, body, (time.monotonic() - t0) * 1000.0)
    r.records = parse_records(body)
    return r


def job_header(reply: Reply, op: str) -> dict:
    """A transport frame is not a valid NH-MESH job response by itself."""
    hdr = reply.header
    if (not hdr or type(hdr.get("v")) is not int or hdr["v"] != 1
            or hdr.get("op") != op or type(hdr.get("ok")) is not bool
            or not isinstance(hdr.get("code"), str)
            or hdr["ok"] != (hdr["code"] == "OK")
            or not isinstance(hdr.get("boot"), str)
            or not re.fullmatch(r"[0-9a-fA-F]{8}", hdr["boot"])):
        raise FrameError(f"invalid {op} header")
    if len(reply.records) != len(reply.lines) or any(
            r.get("t") in ("hdr", "err", "malformed") or not isinstance(r.get("t"), str)
            for r in reply.records[1:]):
        raise FrameError(f"incomplete or malformed {op} records")
    return hdr


def job_record(reply: Reply, hdr: dict, previous: dict | None = None) -> dict:
    jobs = [r for r in reply.records if r.get("t") == "job"]
    if len(jobs) != 1:
        raise FrameError("expected exactly one job record")
    job = jobs[0]
    token = job.get("job")
    count, pages = job.get("records"), job.get("pages")
    if (not isinstance(token, str) or not JOB_TOKEN.fullmatch(token)
            or token[:8].lower() != hdr["boot"].lower()
            or not isinstance(job.get("op"), str) or not job["op"]
            or job.get("state") not in ("running", "done", "failed", "cancelled")
            or not isinstance(job.get("code"), str)
            or type(count) is not int or not 0 <= count <= JOB_MAX_RECORDS
            or type(pages) is not int or not 0 <= pages <= count
            or (pages == 0) != (count == 0)
            or pages * JOB_PAGE_RECORDS < count):
        raise FrameError("invalid job token, state or result counts")
    if previous is not None and (token.lower() != previous["job"].lower()
                                or job["op"] != previous["op"]):
        raise FrameError("job identity changed")
    return job


def load_key(path: str) -> bytes:
    st = os.stat(path)
    if st.st_mode & (stat.S_IRWXG | stat.S_IRWXO):
        raise PermissionError(f"{path} must not be readable by group/others (chmod 600)")
    hexkey = open(path).read().strip()
    key = bytes.fromhex(hexkey)
    if len(key) != 32:
        raise ValueError("key must be 64 hex digits")
    return key


class Client:
    def __init__(self, host: str, port: int = 2323, key: bytes | None = None):
        self.host, self.port, self.key = host, port, key
        self._ctr = 0

    def cmd(self, command: str, deadline: float = RESPONSE_DEADLINE) -> Reply:
        return request(self.host, command, self.port, deadline)

    def caps(self) -> dict:
        r = self.cmd("MESH CAPS")
        caps = next((x for x in r.records if x.get("t") == "caps"), None)
        if not r.ok or not caps:
            raise FrameError("MESH CAPS not answered with a caps record")
        return caps

    def mutate(self, op: str) -> Reply:
        if not self.key:
            raise PermissionError("no key: mutations need --key-file")
        caps = self.caps()
        self._ctr = max(self._ctr, int(caps.get("ctr", 0))) + 1
        op = canonical(op)
        return self.cmd(f"MESH X {self._ctr} {mac16(self.key, caps['boot'], self._ctr, op)} {op}")

    def run_job(self, op: str, timeout: float = 60.0, poll: float = 1.0, mutation: bool = False) -> tuple[Reply, list[dict]]:
        """Return a terminal job with validated result pages, or fail explicitly.

        The job budget begins after the start reply; start has its own bounded
        response deadline. Never replay a start or signed operation on failure.
        A client deadline does not imply the radio job has stopped.
        """
        if not math.isfinite(timeout) or timeout <= 0 or not math.isfinite(poll) or poll <= 0:
            raise ValueError("job timeout and poll interval must be finite and positive")
        start = self.mutate(op) if mutation else self.cmd(f"MESH START {canonical(op)}")
        hdr = job_header(start, "x" if mutation else "start")
        if not start.ok:
            return start, start.records
        if mutation and not any(x.get("t") == "job" for x in start.records):
            return start, start.records  # a synchronous signed operation
        job = job_record(start, hdr)
        token = job["job"]
        end = time.monotonic() + timeout

        def budget() -> float:
            left = end - time.monotonic()
            if left <= 0:
                raise FrameError(f"job {token}: deadline exceeded; radio completion unverified")
            return min(RESPONSE_DEADLINE, left)

        last = start
        while job["state"] == "running":
            time.sleep(min(poll, budget()))
            last = self.cmd(f"MESH POLL {token}", deadline=budget())
            hdr = job_header(last, "poll")
            if not last.ok:
                return last, last.records
            job = job_record(last, hdr, job)

        records = []
        for page in range(1, job["pages"] + 1):
            p = self.cmd(f"MESH PAGE {token} {page}", deadline=budget())
            ph = job_header(p, "page")
            if not p.ok:
                raise FrameError(f"job {token}: page {page} failed ({ph['code']})")
            pj = job_record(p, ph, job)
            if any(pj[k] != job[k] for k in ("state", "code", "records", "pages")):
                raise FrameError(f"job {token}: page {page} changed terminal result")
            # Some NH-MESH v1 replies include an explicit page descriptor;
            # it is metadata, not one of the radio result records.
            descriptors = [x for x in p.records if x.get("t") == "page"]
            if len(descriptors) > 1 or (descriptors and any(
                    descriptors[0].get(k) != v
                    for k, v in (("page", page), ("pages", job["pages"]), ("total", job["records"])))):
                raise FrameError(f"job {token}: page {page} metadata mismatch")
            rows = [x for x in p.records if x.get("t") not in ("hdr", "job", "page")]
            if not 1 <= len(rows) <= JOB_PAGE_RECORDS:
                raise FrameError(f"job {token}: page {page} has invalid record count")
            records.extend(rows)
            if len(records) > job["records"]:
                raise FrameError(f"job {token}: result exceeds declared record count")
        if len(records) != job["records"]:
            raise FrameError(f"job {token}: incomplete result pages")
        return last, [job] + records


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--host", default=os.environ.get("NH_C5_HOST", "10.0.0.92"))
    ap.add_argument("--port", type=int, default=2323)
    ap.add_argument("--key-file", default=os.environ.get("NH_MESH_KEY_FILE"))
    sub = ap.add_subparsers(dest="cmd", required=True)
    sub.add_parser("caps")
    sub.add_parser("status")
    r = sub.add_parser("raw")
    r.add_argument("command")
    j = sub.add_parser("run")
    j.add_argument("op", nargs="+")
    j.add_argument("--timeout", type=float, default=60)
    d = sub.add_parser("do")
    d.add_argument("op", nargs="+")
    ps = sub.add_parser("ping-series")
    ps.add_argument("count", type=int)
    ps.add_argument("--interval", type=float, default=1.0)
    a = ap.parse_args(argv)
    key = load_key(a.key_file) if a.key_file else None
    c = Client(a.host, a.port, key)
    try:
        if a.cmd == "caps":
            print(json.dumps(c.caps(), indent=2))
            return 0
        if a.cmd == "status":
            rep = c.cmd("MESH STATUS")
            for rec in rep.records:
                print(json.dumps(rec))
            return 0 if rep.ok else 1
        if a.cmd == "raw":
            rep = c.cmd(a.command)
            print("\n".join(rep.lines))
            return 0 if (rep.ok or not rep.header) else 1
        if a.cmd in ("run", "do"):
            op = " ".join(a.op)
            last, records = c.run_job(op, timeout=getattr(a, "timeout", 60), mutation=a.cmd == "do")
            for rec in records:
                print(json.dumps(rec))
            job = next((x for x in records if x.get("t") == "job"), None)
            if not last.ok:
                return 1
            if job is None:
                return 0 if a.cmd == "do" else 1
            return 0 if job["state"] == "done" and job["code"] == "OK" else 1
        if a.cmd == "ping-series":
            rtts, failures = [], 0
            for i in range(a.count):
                try:
                    rep = c.cmd("PING", deadline=3.0)
                    if "PONG FROM ESP32-C5" in rep.lines:
                        rtts.append(rep.elapsed_ms)
                    else:
                        failures += 1
                except (OSError, FrameError):
                    failures += 1
                time.sleep(a.interval)
            rtts.sort()
            def pct(p):
                return rtts[min(len(rtts) - 1, int(round(p / 100 * (len(rtts) - 1))))] if rtts else None
            print(json.dumps({"sent": a.count, "ok": len(rtts), "failed": failures, "p50_ms": pct(50),
                              "p95_ms": pct(95), "max_ms": rtts[-1] if rtts else None}))
            return 0 if failures == 0 else 1
    except (OSError, FrameError, PermissionError, ValueError) as e:
        print(f"error: {e}", file=sys.stderr)
        return 2
    return 1


if __name__ == "__main__":
    sys.exit(main())
