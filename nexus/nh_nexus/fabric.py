"""FABRIC: framed NH-MESH requests to a SENTINEL C5, one at a time per C5.

Uses the same client as firmware/c5/tools/nh_mesh.py (vendored as nhmesh.py;
a test keeps the copies identical). NEXUS is read-only: FABRIC refuses to send
MESH X or any mutation, so the C5's authenticated control path stays with the
operator's Cardputer or a separate, explicitly authorized tool.
"""
from __future__ import annotations

import re
import threading
import time
from dataclasses import dataclass, field

from . import nhmesh

READ_ONLY = re.compile(
    r"^(?:PING|VERSION|MESH (?:CAPS|STATUS)"
    r"|MESH START (?:ZB|TH) (?:SCAN|ENERGY)"
    r"|MESH (?:POLL|CANCEL) [0-9A-Fa-f]{8}-\d{1,10}|MESH PAGE [0-9A-Fa-f]{8}-\d{1,10} \d{1,3}"
    r"|MESH ZB (?:DEVICES|NEIGHBORS|REPORTS)(?: \d{1,2})?|MESH TH (?:NEIGHBORS|ROUTERS|ADDRS|BR)(?: \d{1,2})?)$")


class Refused(Exception):
    pass


@dataclass
class Backoff:
    base: float = 2.0
    cap: float = 300.0
    failures: int = 0
    until: float = 0.0

    def ready(self, now: float) -> bool:
        return now >= self.until

    def failed(self, now: float) -> None:
        self.failures += 1
        self.until = now + min(self.cap, self.base * (2 ** min(self.failures - 1, 16)))

    def ok(self) -> None:
        self.failures = 0
        self.until = 0.0


@dataclass
class Sentinel:
    name: str
    host: str
    port: int = 2323
    lock: threading.Lock = field(default_factory=threading.Lock, repr=False)
    backoff: Backoff = field(default_factory=Backoff)

    def call(self, command: str, deadline: float = nhmesh.RESPONSE_DEADLINE, request=nhmesh.request) -> nhmesh.Reply:
        if not READ_ONLY.match(command):
            raise Refused(f"NEXUS sends read-only commands only: {command!r}")
        with self.lock:  # one framed session per C5 at a time
            return request(self.host, command, self.port, deadline)
