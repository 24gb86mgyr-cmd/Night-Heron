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
    """Reports liveness from per-component heartbeats on its own database
    connection, so a slow C5 request or broker never blocks /healthz."""

    LIMITS = {"observer": 120.0, "delivery": 30.0}  # seconds without a heartbeat before "stalled"

    def __init__(self, db: Path, publisher: Publisher | None, started: float, clock=time.time):
        self.db, self.publisher, self.started, self.clock = db, publisher, started, clock
        self.beats: dict[str, float] = {}
        self.lock = threading.Lock()  # guards only this object's own connection
        self._chronicle: Chronicle | None = None

    def beat(self, name: str) -> None:
        self.beats[name] = self.clock()

    def snapshot(self) -> dict:
        now = self.clock()
        with self.lock:
            if self._chronicle is None:
                self._chronicle = Chronicle(self.db)
            st = self._chronicle.stats()
        ages = {k: round(now - v, 1) for k, v in self.beats.items()}
        stalled = [k for k, lim in self.LIMITS.items() if k in self.beats and now - self.beats[k] > lim]
        missing = [k for k in self.LIMITS if k not in self.beats and now - self.started > self.LIMITS[k]]
        return {"service": "nexus", "version": __version__, "ok": not stalled and not missing,
                "uptime_s": round(now - self.started), "heartbeat_age_s": ages, "stalled": stalled + missing,
                "mqtt": None if self.publisher is None else ("connected" if self.publisher.connected else "disconnected"),
                "chronicle": st}

    def close(self) -> None:
        with self.lock:
            if self._chronicle:
                self._chronicle.close()
                self._chronicle = None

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


def run(cfg: dict, once: bool = False, stop: threading.Event | None = None) -> int:
    """Observation and delivery run on separate threads with separate CHRONICLE
    connections (SQLite WAL), so a long scan never delays publication, ingest
    or health. CHRONICLE itself is the bounded queue between them."""
    path = db_path(cfg)
    Chronicle(path).close()  # migrate once before the workers start
    targets = targets_from(cfg)
    stop = stop or threading.Event()
    publisher = client = None
    mqtt_cfg = cfg.get("mqtt", {})
    delivery_db = Chronicle(path)
    if mqtt_cfg.get("enabled"):
        client = make_paho_client(mqtt_cfg, client_id=f"nexus-{os.uname().nodename}")
        publisher = Publisher(delivery_db, client, __version__, [t.sentinel.name for t in targets])
        client.on_connect, client.on_disconnect = publisher.on_connect, publisher.on_disconnect
        client.connect_async(mqtt_cfg.get("host", "127.0.0.1"), int(mqtt_cfg.get("port", 1883)), keepalive=30)
        client.loop_start()
    health = Health(path, publisher, time.time())
    srv = health.serve(cfg["health"]["bind"], int(cfg["health"]["port"]))
    if threading.current_thread() is threading.main_thread():
        for sig in (signal.SIGTERM, signal.SIGINT):
            signal.signal(sig, lambda *_: stop.set())

    def observe():
        ch = Chronicle(path)

        def wait(seconds: float) -> None:  # job polling sleeps here, beating as it goes
            health.beat("observer")
            stop.wait(seconds)

        observer = Observer(ch, targets, sleep=wait)
        try:
            while not stop.is_set():
                health.beat("observer")
                observer.tick()
                health.beat("observer")
                if once:
                    break
                stop.wait(1.0)
        finally:
            ch.close()

    worker = threading.Thread(target=observe, name="observer", daemon=True)
    worker.start()
    receiver_db = cfg.get("centinel", {}).get("receiver_db")
    next_prune = 0.0
    log.info("NEXUS %s: %d sentinel(s), chronicle %s, health %s:%s", __version__, len(targets), path,
             cfg["health"]["bind"], cfg["health"]["port"])
    try:
        while not stop.is_set():
            health.beat("delivery")
            if receiver_db:
                centinel.ingest(delivery_db, receiver_db)
            if publisher:
                publisher.flush()
            if time.time() >= next_prune:
                removed = delivery_db.prune(float(cfg["nexus"]["retention_days"]))
                if removed:
                    log.info("retention: removed %d rows", removed)
                next_prune = time.time() + 3600
            health.beat("delivery")
            if once:
                worker.join()
                if publisher:
                    publisher.flush()
                break
            stop.wait(1.0)
    finally:
        stop.set()
        worker.join(timeout=60)
        srv.shutdown()
        srv.server_close()
        if publisher:
            client.publish("night-heron/nexus/status",
                           json.dumps({"state": "offline", "version": __version__}).encode(), qos=1, retain=True)
            client.loop_stop()
            client.disconnect()
        health.close()
        delivery_db.close()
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
