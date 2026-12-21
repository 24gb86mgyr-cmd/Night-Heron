"""OBSERVER: bounded, read-only collection from each SENTINEL into CHRONICLE.

Validated job replies become observations; rejected/incomplete job results
are transport events, not completed jobs. Other framed observations retain
their existing collection path. Nothing is inferred from absence: a C5 that does not answer
is recorded as a transport error, never as "no devices".
"""
from __future__ import annotations

import math
import socket
import time
import uuid
from dataclasses import dataclass, field

from . import nhmesh
from .chronicle import Chronicle
from .fabric import Refused, Sentinel

MIN_POLL_SECONDS = 30
MIN_JOB_SECONDS = 600


@dataclass
class ScheduledJob:
    command: str  # e.g. "MESH START ZB SCAN"
    every_seconds: int
    next_at: float = 0.0


@dataclass
class Target:
    sentinel: Sentinel
    poll_seconds: int = 60
    jobs: list[ScheduledJob] = field(default_factory=list)
    next_poll: float = 0.0
    profile: str | None = None
    proto: str | None = None


class Observer:
    def __init__(self, chronicle: Chronicle, targets: list[Target], clock=time.monotonic, sleep=time.sleep,
                 request=nhmesh.request, deadline=nhmesh.RESPONSE_DEADLINE, stopping=lambda: False, admit=lambda: True):
        self.chronicle, self.targets, self.clock, self.sleep, self.request = chronicle, targets, clock, sleep, request
        self.deadline, self.stopping, self.admit = deadline, stopping, admit
        self.observer_boot = 'legacy:' + uuid.uuid4().hex
        self.legacy_sequence = 0
        for t in targets:
            t.poll_seconds = max(MIN_POLL_SECONDS, int(t.poll_seconds))
            for j in t.jobs:
                j.every_seconds = max(MIN_JOB_SECONDS, int(j.every_seconds))

    def call(self, target: Target, command: str, *, persist=True, deadline=None) -> nhmesh.Reply | None:
        if self.stopping() or not self.admit():
            return None
        s = target.sentinel
        try:
            reply = s.call(command, deadline=self.deadline if deadline is None else deadline, request=self.request)
        except Refused:
            raise
        except (OSError, socket.timeout, nhmesh.FrameError, ValueError) as e:
            self.chronicle.transport_error(s.name, command, f"{type(e).__name__}: {e}")
            s.backoff.failed(self.clock())
            return None
        if not persist:
            return reply  # job callers validate before writing any observations
        s.backoff.ok()
        if reply.header:
            self.chronicle.record(s.name, command, reply.records)
        elif command not in ("MESH CAPS", "VERSION", "PING"):
            self.chronicle.transport_error(s.name, command, "reply without NH-MESH header")
        return reply

    def poll(self, target: Target) -> bool:
        target.profile = target.proto = None  # do not reuse capabilities from a prior boot
        caps = self.call(target, "MESH CAPS")
        if not caps:
            return False
        if not caps.header:
            # A legacy image may answer with text. A delivered frame is not proof
            # of a working application; require both explicit identity and PONG.
            version = self.call(target, "VERSION")
            pong = self.call(target, "PING") if version else None
            prefix = "ESP32-C5 BRIDGE VERSION: "
            versions = [line[len(prefix):] for line in version.lines
                        if line.startswith(prefix)] if version else []
            if not pong or len(versions) != 1 or not any(
                    line in ("PONG", "PONG FROM ESP32-C5") for line in pong.lines):
                self.chronicle.transport_error(target.sentinel.name, "VERSION/PING", "unrecognized legacy response")
                return False
            self.legacy_sequence += 1
            self.chronicle.add_telemetry(target.sentinel.name, self.observer_boot, self.legacy_sequence,
                                         self.chronicle.clock(), {"transport": "legacy_tcp",
                                         "firmware": versions[0][:100], "rtt_ms": pong.elapsed_ms})
            target.profile = "legacy"
            return True
        rec = next((r for r in caps.records if r.get("t") == "caps"), {})
        if not caps.ok or caps.header.get("v") != 1 or rec.get("schema") != 1:
            self.chronicle.transport_error(target.sentinel.name, "MESH CAPS", "unsupported or unsuccessful capability response")
            return False
        status = self.call(target, "MESH STATUS")
        if not status or not status.ok or not status.header or status.header.get("v") != 1 or status.header.get("boot") != caps.header.get("boot"):
            return False
        target.profile, target.proto = rec.get("profile"), rec.get("proto")
        return True

    def run_job(self, target: Target, command: str, timeout: float = 120.0, poll: float = 2.0) -> str:
        """Collect an identified read-only job, never reporting incomplete results as done.

        Persist validated running replies immediately. Commit the terminal reply
        together with all validated pages; otherwise a rejected/missing page
        could publish a false successful job through CHRONICLE.
        """
        if not math.isfinite(timeout) or timeout <= 0 or not math.isfinite(poll) or poll <= 0:
            raise ValueError("job timeout and poll interval must be finite and positive")
        parts = command.split()
        proto = parts[2].lower() if len(parts) > 2 else ""
        if target.proto != proto:
            return "skipped"
        expected_op = ".".join(parts[2:]).lower()
        source = target.sentinel.name
        pending = []
        result_kind = {"zb.scan": "zb.net", "zb.energy": "zb.ed",
                       "th.scan": "th.net", "th.energy": "th.ed"}.get(expected_op)
        seen = set()
        current = command

        def fail(state, reason):
            self.chronicle.transport_error(source, current, reason)
            target.sentinel.backoff.failed(self.clock())
            return state

        def validate(reply, kind, previous=None):
            hdr = nhmesh.job_header(reply, kind)
            if not reply.ok:
                raise nhmesh.FrameError("unsuccessful job reply")
            seq = hdr.get("seq")
            if type(seq) is not int or not 0 <= seq <= 2**63-1 or seq in seen:
                raise nhmesh.FrameError("invalid or repeated reply sequence")
            job = nhmesh.job_record(reply, hdr, previous)
            if job["op"] != expected_op or job.get("mut") is not False:
                raise nhmesh.FrameError("unexpected job operation or mutation flag")
            seen.add(seq)
            return job

        def budget():
            left = end - self.clock()
            if left <= 0:
                raise TimeoutError("job deadline exceeded; radio completion unverified")
            return min(self.deadline, left)

        def record_running(reply):
            if not self.chronicle.record(source, current, reply.records):
                raise nhmesh.FrameError("unrecordable job reply")
            target.sentinel.backoff.ok()

        try:
            reply = self.call(target, current, persist=False)
            if reply is None:
                return "stopping" if self.stopping() else "transport-error"
            job = validate(reply, "start")
            token = job["job"].upper()
            end = self.clock() + timeout  # start has its own response deadline

            while job["state"] == "running":
                record_running(reply)
                if self.stopping():
                    return "stopping"
                self.sleep(min(poll, budget()))
                if self.stopping():
                    return "stopping"
                current = f"MESH POLL {token}"
                reply = self.call(target, current, persist=False, deadline=budget())
                if reply is None:
                    return "stopping" if self.stopping() else ("timeout" if self.clock() >= end else "transport-error")
                budget()
                job = validate(reply, "poll", job)

            pending.append((current, reply.records))
            count = 0
            for page in range(1, job["pages"] + 1):
                if self.stopping():
                    return "stopping"
                current = f"MESH PAGE {token} {page}"
                reply = self.call(target, current, persist=False, deadline=budget())
                if reply is None:
                    return "stopping" if self.stopping() else ("timeout" if self.clock() >= end else "transport-error")
                budget()
                pj = validate(reply, "page", job)
                if any(pj[k] != job[k] for k in ("state", "code", "records", "pages")):
                    raise nhmesh.FrameError("page changed terminal result")
                descriptors = [x for x in reply.records if x.get("t") == "page"]
                if len(descriptors) > 1 or (descriptors and any(
                        descriptors[0].get(k) != v for k, v in
                        (("page", page), ("pages", job["pages"]), ("total", job["records"])))):
                    raise nhmesh.FrameError("page metadata mismatch")
                rows = [x for x in reply.records if x.get("t") not in ("hdr", "job", "page")]
                if not 1 <= len(rows) <= nhmesh.JOB_PAGE_RECORDS:
                    raise nhmesh.FrameError("invalid page record count")
                if result_kind is not None and any(x.get("t") != result_kind for x in rows):
                    raise nhmesh.FrameError("unexpected radio result type")
                count += len(rows)
                if count > job["records"]:
                    raise nhmesh.FrameError("excess result records")
                pending.append((current, reply.records))
            if count != job["records"]:
                raise nhmesh.FrameError("incomplete result pages")
            if self.stopping() or not self.admit():
                return "stopping" if self.stopping() else "storage-paused"

            # CHRONICLE.record uses a nested savepoint for each reply.
            # A reader/publisher never sees a terminal success with missing pages.
            db = self.chronicle.db
            db.execute("SAVEPOINT observer_job")
            try:
                for cmd, records in pending:
                    if not self.chronicle.record(source, cmd, records):
                        raise nhmesh.FrameError("unrecordable terminal job reply")
                db.execute("RELEASE observer_job")
            except BaseException:
                db.execute("ROLLBACK TO observer_job")
                db.execute("RELEASE observer_job")
                raise
            target.sentinel.backoff.ok()
            if job["state"] == "done" and job["code"] != "OK":
                return "failed"
            return job["state"]
        except TimeoutError as exc:
            # The local deadline is not proof of cancellation on the radio.
            # Do not issue a new request after exhausting the job budget.
            return fail("timeout", str(exc))
        except nhmesh.FrameError as exc:
            return fail("invalid", str(exc))

    def tick(self) -> int:
        """Runs whatever is due. Returns the number of targets contacted."""
        now, contacted = self.clock(), 0
        for t in self.targets:
            if not t.sentinel.backoff.ready(now) or now < t.next_poll:
                continue
            contacted += 1
            t.next_poll = now + t.poll_seconds
            if not self.poll(t):
                continue
            for j in t.jobs:
                if self.stopping():
                    break
                if now >= j.next_at:
                    j.next_at = now + j.every_seconds
                    self.run_job(t, j.command)
        return contacted
