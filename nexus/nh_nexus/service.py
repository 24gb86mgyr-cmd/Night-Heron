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
    if not once:
        from .convergence import run_supervised
        return run_supervised(cfg)
    chronicle = Chronicle(db_path(cfg))
    targets = targets_from(cfg)
    observer = Observer(chronicle, targets)
    publisher = None
    mqtt_cfg = cfg.get("mqtt", {})
    if mqtt_cfg.get("enabled"):
        client = make_paho_client(mqtt_cfg, client_id=f"nexus-{os.uname().nodename}")
        publisher = Publisher(chronicle, client, __version__, [t.sentinel.name for t in targets])
        client.on_connect, client.on_disconnect = publisher.on_connect, publisher.on_disconnect
        client.connect_async(mqtt_cfg.get("host", "127.0.0.1"), int(mqtt_cfg.get("port", 1883)), keepalive=30)
        client.loop_start()
    health = Health(chronicle, publisher, time.time())
    srv = health.serve(cfg["health"]["bind"], int(cfg["health"]["port"]))
    stop = threading.Event()
    for sig in (signal.SIGTERM, signal.SIGINT):
        signal.signal(sig, lambda *_: stop.set())
    receiver_db = cfg.get("centinel", {}).get("receiver_db")
    next_prune = 0.0
    log.info("NEXUS %s: %d sentinel(s), chronicle %s, health %s:%s", __version__, len(targets), db_path(cfg),
             cfg["health"]["bind"], cfg["health"]["port"])
    try:
        while not stop.is_set():
            with health.lock:
                observer.tick()
                if receiver_db:
                    centinel.ingest(chronicle, receiver_db)
                if publisher:
                    publisher.flush()
                if time.time() >= next_prune:
                    removed = chronicle.prune(float(cfg["nexus"]["retention_days"]))
                    if removed:
                        log.info("retention: removed %d rows", removed)
                    next_prune = time.time() + 3600
            health.last_tick = time.time()
            if once:
                break
            stop.wait(1.0)
    finally:
        srv.shutdown()
        srv.server_close()
        if publisher:
            publisher.client.publish("night-heron/nexus/status",
                                     json.dumps({"state": "offline", "version": __version__}).encode(), qos=1, retain=True)
            publisher.client.loop_stop()
            publisher.client.disconnect()
        chronicle.close()
    return 0


def main(argv=None) -> int:
    p = argparse.ArgumentParser(prog="nh_nexus")
    p.add_argument("--config", default="/etc/night-heron/nexus.toml")
    sub = p.add_subparsers(dest="cmd", required=True)
    sub.add_parser("run").add_argument("--once", action="store_true")
    sub.add_parser("status")
    sub.add_parser("migrate")
    for name in ("export", "restore", "backup"):
        sub.add_parser(name).add_argument("file")
    a = p.parse_args(argv)
    logging.basicConfig(level=logging.INFO, format="%(levelname)s %(name)s: %(message)s")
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
