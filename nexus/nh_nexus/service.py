"""NEXUS service: OBSERVER + CENTINEL ingest + MQTT publication + health.

  python -m nh_nexus run --config /etc/night-heron/nexus.toml
  python -m nh_nexus status|export <file>|restore <file>|backup <file>|migrate --config ...
"""
from __future__ import annotations

import argparse
import ipaddress
import json
import logging
import os
import signal
import sys
import threading
import time
import tomllib
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

from . import __version__, centinel
from .chronicle import Chronicle
from .fabric import Sentinel
from .observer import Observer, ScheduledJob, Target
from .publisher import Publisher, make_paho_client

log = logging.getLogger("nh_nexus")


def load_config(path: str) -> dict:
    with open(path, "rb") as f:
        cfg = tomllib.load(f)
    cfg.setdefault("nexus", {}).setdefault("state_dir", "/var/lib/night-heron")
    cfg["nexus"].setdefault("retention_days", 90)
    cfg.setdefault("health", {}).setdefault("bind", "127.0.0.1")
    cfg["health"].setdefault("port", 8787)
    return cfg


def check_bind(addr: str) -> str:
    """Dashboards and health bind to loopback or an approved private address only."""
    ip = ipaddress.ip_address(addr)
    if not (ip.is_loopback or ip.is_private) or ip.is_unspecified:
        raise ValueError(f"refusing to bind {addr}: use loopback or a private LAN address, never a wildcard")
    return addr


def targets_from(cfg: dict) -> list[Target]:
    out = []
    for s in cfg.get("sentinel", []):
        jobs = [ScheduledJob(j["command"], int(j.get("every_seconds", 3600))) for j in s.get("jobs", [])]
        out.append(Target(Sentinel(s["name"], s["host"], int(s.get("port", 2323))), int(s.get("poll_seconds", 60)), jobs))
    return out


def db_path(cfg: dict) -> Path:
    return Path(cfg["nexus"]["state_dir"]) / "chronicle.sqlite"


class Health:
    def __init__(self, chronicle: Chronicle, publisher: Publisher | None, started: float):
        self.chronicle, self.publisher, self.started = chronicle, publisher, started
        self.last_tick = 0.0
        self.lock = threading.Lock()

    def snapshot(self) -> dict:
        with self.lock:
            st = self.chronicle.stats()
        now = time.time()
        loop_ok = now - self.last_tick < 30
        return {"service": "nexus", "version": __version__, "ok": loop_ok, "uptime_s": round(now - self.started),
                "loop_age_s": round(now - self.last_tick, 1) if self.last_tick else None,
                "mqtt": None if self.publisher is None else ("connected" if self.publisher.connected else "disconnected"),
                "chronicle": st}

    def serve(self, bind: str, port: int) -> ThreadingHTTPServer:
        health = self

        class Handler(BaseHTTPRequestHandler):
            def do_GET(self):  # noqa: N802
                if self.path not in ("/healthz", "/status"):
                    self.send_error(404)
                    return
                snap = health.snapshot()
                body = json.dumps(snap, indent=1).encode()
                self.send_response(200 if snap["ok"] or self.path == "/status" else 503)
                self.send_header("Content-Type", "application/json")
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)

            def log_message(self, *args):
                pass

        srv = ThreadingHTTPServer((check_bind(bind), port), Handler)
        threading.Thread(target=srv.serve_forever, name="health", daemon=True).start()
        return srv


def run(cfg: dict, once: bool = False) -> int:
    from .convergence import run_supervised
    return run_supervised(cfg, once=once)


def main(argv=None) -> int:
    p = argparse.ArgumentParser(prog="nh_nexus")
    p.add_argument("--config", default="/etc/night-heron/nexus.toml")
    sub = p.add_subparsers(dest="cmd", required=True)
    sub.add_parser("run").add_argument("--once", action="store_true")
    sub.add_parser("status")
    sub.add_parser("migrate")
    d=sub.add_parser("doctor")
    d.add_argument("--json",action="store_true")
    d.add_argument("--network",action="store_true")
    d.add_argument("--mqtt-acl",action="store_true",help="test ACL file on a disposable loopback broker only")
    d.add_argument("--config",default=argparse.SUPPRESS)
    for name in ("export", "restore", "backup"):
        sub.add_parser(name).add_argument("file")
    a = p.parse_args(argv)
    logging.basicConfig(level=logging.INFO, format="%(levelname)s %(name)s: %(message)s")
    if a.cmd == "doctor":
        from .doctor import doctor
        try:
            cfg=load_config(a.config)
            rc,checks=doctor(cfg,network=a.network,mqtt_acl=a.mqtt_acl)
        except (OSError,ValueError,TypeError,KeyError):
            rc,checks=2,[{"id":"C-01","status":"FAIL","message":"Configuration could not be loaded"}]
        if a.json:
            print(json.dumps({"schema":"NH-DOCTOR-1","checks":checks,"exit":rc}))
        else:
            for c in checks:print("[{}] {} {}".format(c["status"],c["id"],c["message"]))
        return rc
    cfg = load_config(a.config)
    if a.cmd == "run":
        return run(cfg, once=a.once)
    ch = Chronicle(db_path(cfg))
    try:
        if a.cmd == "status":
            print(json.dumps(ch.stats(), indent=1))
        elif a.cmd == "migrate":
            print(f"schema version {ch.migrate()}")
        elif a.cmd == "export":
            print(f"exported {ch.export(a.file)} rows to {a.file}")
        elif a.cmd == "restore":
            ins, dup = ch.restore(a.file)
            print(f"restored {ins} rows ({dup} already present)")
        elif a.cmd == "backup":
            ch.backup(a.file)
            print(f"backup written to {a.file}")
    finally:
        ch.close()
    return 0


if __name__ == "__main__":
    sys.exit(main())
