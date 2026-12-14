"""OBSERVER: bounded, read-only collection from each SENTINEL into CHRONICLE.

Every reply with an NH-MESH header becomes an observation; every failure is a
transport event. Nothing is inferred from absence: a C5 that does not answer
is recorded as a transport error, never as "no devices".
"""
from __future__ import annotations

import socket
import time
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
                 request=nhmesh.request):
        self.chronicle, self.targets, self.clock, self.sleep, self.request = chronicle, targets, clock, sleep, request
        for t in targets:
            t.poll_seconds = max(MIN_POLL_SECONDS, int(t.poll_seconds))
            for j in t.jobs:
                j.every_seconds = max(MIN_JOB_SECONDS, int(j.every_seconds))

    def call(self, target: Target, command: str) -> nhmesh.Reply | None:
        s = target.sentinel
        try:
            reply = s.call(command, request=self.request)
        except Refused:
            raise
        except (OSError, socket.timeout, nhmesh.FrameError, ValueError) as e:
            self.chronicle.transport_error(s.name, command, f"{type(e).__name__}: {e}")
            s.backoff.failed(self.clock())
            return None
        s.backoff.ok()
        if reply.header:
            self.chronicle.record(s.name, command, reply.records)
        else:
            # A legacy or non-mesh image answered without a header: keep the evidence.
            self.chronicle.transport_error(s.name, command, "reply without NH-MESH header: " + " | ".join(reply.lines[:3])[:160])
        return reply

    def poll(self, target: Target) -> bool:
        caps = self.call(target, "MESH CAPS")
        if not caps:
            return False
        rec = next((r for r in caps.records if r.get("t") == "caps"), {})
        target.profile, target.proto = rec.get("profile"), rec.get("proto")
        return self.call(target, "MESH STATUS") is not None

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
            if self.clock() - t0 > timeout:
                self.call(target, f"MESH CANCEL {token}")
                return "timeout"
            self.sleep(poll)
            r = self.call(target, f"MESH POLL {token}")
            if not r:
                return "transport-error"
            job = next((x for x in r.records if x.get("t") == "job"), job)
            if r.header and not r.header.get("ok"):
                return "invalid"
        for page in range(1, min(int(job.get("pages", 0)), 64) + 1):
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
                if now >= j.next_at:
                    j.next_at = now + j.every_seconds
                    self.run_job(t, j.command)
        return contacted
