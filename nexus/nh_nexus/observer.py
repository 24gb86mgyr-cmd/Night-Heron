"""OBSERVER: bounded, read-only collection from each SENTINEL into CHRONICLE.

Every reply with an NH-MESH header becomes an observation; every failure is a
transport event. Nothing is inferred from absence: a C5 that does not answer
is recorded as a transport error, never as "no devices".
"""
from __future__ import annotations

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
    def __init__(self, chronicle: Chronicle, targets: list[Target], clock=time.time, sleep=time.sleep,
                 request=nhmesh.request, deadline=nhmesh.RESPONSE_DEADLINE, stopping=lambda: False, admit=lambda: True):
        self.chronicle, self.targets, self.clock, self.sleep, self.request = chronicle, targets, clock, sleep, request
        self.deadline, self.stopping, self.admit = deadline, stopping, admit
        self.observer_boot = 'legacy:' + uuid.uuid4().hex
        self.legacy_sequence = 0
        for t in targets:
            t.poll_seconds = max(MIN_POLL_SECONDS, int(t.poll_seconds))
            for j in t.jobs:
                j.every_seconds = max(MIN_JOB_SECONDS, int(j.every_seconds))

    def call(self, target: Target, command: str) -> nhmesh.Reply | None:
        if self.stopping() or not self.admit():
            return None
        s = target.sentinel
        try:
            reply = s.call(command, deadline=self.deadline, request=self.request)
        except Refused:
            raise
        except (OSError, socket.timeout, nhmesh.FrameError, ValueError) as e:
            self.chronicle.transport_error(s.name, command, f"{type(e).__name__}: {e}")
            s.backoff.failed(self.clock())
            return None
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
        """Runs one read-only job to completion and stores every reply. Returns the final state."""
        proto = command.split()[2].lower() if len(command.split()) > 2 else ""
        if target.proto != proto:
            return "skipped"  # this C5 image does not run that protocol; not an error
        start = self.call(target, command)
        job = next((r for r in start.records if r.get("t") == "job"), None) if start else None
        if not job:
            return "not-started"
        token, t0 = job["job"].upper(), self.clock()
        while job.get("state") == "running":
            if self.stopping():
                return "stopping"
            if self.clock() - t0 > timeout:
                self.call(target, f"MESH CANCEL {token}")
                return "timeout"
            self.sleep(poll)
            if self.stopping():
                return "stopping"
            r = self.call(target, f"MESH POLL {token}")
            if not r:
                return "transport-error"
            job = next((x for x in r.records if x.get("t") == "job"), job)
            if r.header and not r.header.get("ok"):
                return "invalid"
        for page in range(1, min(int(job.get("pages", 0)), 64) + 1):
            if self.stopping():
                return "stopping"
            if not self.call(target, f"MESH PAGE {token} {page}"):
                return "transport-error"
        return str(job.get("state"))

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
