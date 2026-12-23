"""NH-FABRIC-02: independent NEXUS workers and a read-only WATCHTOWER view.

No firmware or signing keys are needed here. Configured names are local
enrollment labels, not cryptographic identities. Native protocol records
remain intact in CHRONICLE. Each worker owns its SQLite connection.
"""
from __future__ import annotations

import copy
import ipaddress
import json
import logging
import math
import re
import signal
import sqlite3
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

from . import __version__, centinel
from .chronicle import Chronicle
from . import projection as privacy
from .observer import Observer
from .publisher import Publisher, make_paho_client

SCHEMA = "NH-OBSERVATION-1"
TOPIC = "night-heron/nexus/watchtower"
NAME = re.compile(r"[a-zA-Z0-9][a-zA-Z0-9_-]{0,63}\Z")
log = logging.getLogger(__name__)


def validate(cfg):
    names, endpoints = set(), set()
    for row in cfg.get("sentinel", []):
        name = row["name"]
        if not NAME.fullmatch(name) or name in names:
            raise ValueError("invalid or duplicate sentinel name")
        endpoint = (row["host"], int(row.get("port", 2323)))
        if endpoint in endpoints:
            raise ValueError("duplicate configured sentinel endpoint")
        names.add(name)
        endpoints.add(endpoint)
    journals = []
    if cfg.get("centinel", {}).get("receiver_db"):
        c = cfg["centinel"]
        journals.append((c.get("source", "centinel"), c["receiver_db"], "centinel_udp"))
    for b in cfg.get("ble_journal", []):
        journals.append((b["source"], b["path"], "ble"))
    paths = set()
    for name, path, kind in journals:
        if not NAME.fullmatch(name):
            raise ValueError("invalid journal source")
        p = str(Path(path).resolve())
        if p in paths:
            raise ValueError("journal path enrolled more than once")
        paths.add(p)
        names.add(name)
    return names, journals


def envelope(node, transport, at, boot, sequence, uptime_ms, data, now, ttl, trust):
    age = max(0, now - at)
    state = "clock_uncertain" if at > now + 5 else ("fresh" if age <= ttl else "stale")
    return {"schema": SCHEMA, "node": node, "transport": transport,
            "received_at": at, "age_s": round(age, 1), "freshness": state,
            "fresh_for_s": ttl, "boot_id": boot, "sequence": sequence,
            "device_uptime_ms": uptime_ms, "provenance": trust, "data": data}


def fields(obj, keys):
    return {k: obj[k] for k in keys if k in obj and type(obj[k]) in (str, bool, int, float)}


def watchtower(ch, names, ttl_by_node, now=None):
    """Normalized latest observations; no assertion that two transports share a boot."""
    now = time.time() if now is None else now
    nodes = {}
    for node in sorted(names):
        channels = {}
        # Latest status from the most recently observed boot, not an old boot.
        row = ch.db.execute(
            "SELECT received_at,boot_id,sequence,mcu_uptime_ms,fw,profile,records "
            "FROM observations WHERE source=? AND op='status' AND ok=1 "
            "AND boot_id=(SELECT boot_id FROM observations WHERE source=? ORDER BY received_at DESC,id DESC LIMIT 1) "
            "ORDER BY received_at DESC,id DESC LIMIT 1", (node,node)).fetchone()
        if row:
            at, boot, seq, up, fw, profile, records = row
            records = privacy.records(json.loads(records))[0]
            status = next((r for r in records if r.get("t") == "status"), {})
            data = {"firmware": fw if privacy.fw(fw) else None, "profile": profile if privacy.profile(profile) else None,
                    **fields(status, ("gov","owner","heap","heap_min","psram","job"))}
            latest = ch.latest(node)
            caps = latest.get("caps", {})
            data["capabilities"] = fields(caps, ("schema","profile","proto","features"))
            channels["mesh_tcp"] = envelope(node,"mesh_tcp",at,boot,seq,up,data,now,
                                             ttl_by_node.get(node,120),"unauthenticated_framed_reply")
        # Use separate transport namespaces. Receiver/observer boots are not
        # device boots for BLE and legacy TCP; those envelopes say so explicitly.
        for transport, predicate, ttl, trust in (
            ("centinel_udp","boot_id NOT LIKE 'ble:%' AND boot_id NOT LIKE 'legacy:%'",45,"local_receiver_journal"),
            ("ble","boot_id LIKE 'ble:%'",90,"unauthenticated_advertisement"),
            ("legacy_tcp","boot_id LIKE 'legacy:%'",ttl_by_node.get(node,120),"unauthenticated_framed_reply"),
        ):
            row = ch.db.execute("SELECT received_at,boot_id,sequence,sample FROM telemetry WHERE source=? AND "
                                + predicate + " ORDER BY received_at DESC,sequence DESC LIMIT 1",(node,)).fetchone()
            if not row:
                continue
            at,boot,seq,sample = row
            sample = privacy.telemetry(json.loads(sample))
            if not isinstance(sample,dict):
                continue
            if transport == "centinel_udp":
                data = fields(sample,("heap_free","heap_min","rssi_dbm","reset_reason","uptime_s"))
                up = sample.get("uptime_s")
                epoch = boot
            elif transport == "ble":
                data = fields(sample,("schema","flags","device_sequence","device_uptime_s","rssi_dbm"))
                up = sample.get("device_uptime_s")
                epoch = None
            else:
                data = fields(sample,("firmware","rtt_ms"))
                up,epoch = None,None
            e = envelope(node,transport,at,epoch,seq if epoch else None,
                         up*1000 if type(up) is int and up>=0 else None,data,now,ttl,trust)
            if epoch is None:
                e["observer_boot_id"],e["observer_sequence"] = boot,seq
            channels[transport] = e
        nodes[node] = {"channels":channels,"state":"observed" if channels else "unobserved"}
    return {"schema":"NH-WATCHTOWER-1","generated_at":now,"nodes":nodes}


def import_ble(ch, path, source, admit=lambda:True):
    """Read only the explicitly configured collector journal. Re-read a bounded
    recent window; the destination primary key deduplicates across restarts."""
    try:
        with sqlite3.connect(Path(path).resolve().as_uri()+"?mode=ro", uri=True, timeout=2) as db:
            rows = db.execute("SELECT boot,seq,received,sample FROM telemetry ORDER BY received DESC LIMIT 500").fetchall()
    except sqlite3.OperationalError:
        return 0
    count = 0
    for boot,seq,at,raw in reversed(rows):
        if not admit():break
        try:
            sample = json.loads(raw)
            if not isinstance(sample,dict) or sample.get("transport")!="ble" or not re.fullmatch(r"ble:[0-9a-f]{32}",boot):
                continue
            count += ch.add_telemetry(source,boot,int(seq),float(at),sample)
        except (ValueError,TypeError):
            continue
    return count


class State:
    """Only bounded in-memory copies are used by HTTP; no I/O under this lock."""
    def __init__(self):
        self.lock = threading.Lock()
        self.workers = {}
        self.continuity = (None, {})
        self.view = {"schema":"NH-WATCHTOWER-1","generated_at":None,"nodes":{}}

    def beat(self,name,phase,limit,error=None):
        with self.lock:
            self.workers[name] = (time.monotonic(),phase,limit,error)

    def set_view(self,view,continuity=None):
        with self.lock:
            self.view = view
            if continuity is not None:
                self.continuity = continuity

    def snapshot(self,include_device_health=True):
        with self.lock:
            workers = dict(self.workers)
            view = copy.deepcopy(self.view)
        now = time.monotonic()
        states = {name:{"phase":phase,"age_s":round(now-at,1),
                        "healthy":phase!="failed" and now-at<=limit,"error":error}
                  for name,(at,phase,limit,error) in workers.items()}
        # Age cached observations on every HTTP request, including a stalled snapshot worker.
        wall = time.time()
        for node in view["nodes"].values():
            for item in node["channels"].values():
                age = max(0,wall-item["received_at"])
                item["age_s"] = round(age,1)
                item["freshness"] = "clock_uncertain" if item["received_at"]>wall+5 else (
                    "fresh" if age<=item["fresh_for_s"] else "stale")
        from .health_view import age_entry
        if include_device_health:
            for item in view.get("device_health",{}).values():age_entry(item,wall)
        else:
            # Health measurements are loopback only. Do not broaden the
            # existing external MQTT WATCHTOWER projection implicitly.
            view.pop("device_health",None)
        healthy=bool(states) and all(w["healthy"] and w["phase"] not in ("storage_paused","disconnected") for w in states.values())
        healthy=healthy and not view.get("storage",{}).get("over_budget",False)
        return {"service":"nexus","version":__version__,"ok":healthy,
                "workers":states,**view}


def http_server(state, bind, port, health_ingest=None):
    from .service import check_bind
    if not ipaddress.ip_address(bind).is_loopback:
        raise ValueError("NEXUS core health must bind to loopback")
    class Handler(BaseHTTPRequestHandler):
        timeout=3
        def do_POST(self):
            from .health_handoff import signed_request,reply
            from .ingest_health import Reject
            if self.path!="/internal/health" or health_ingest is None:
                reply(self,404);return
            try:
                headers,body=signed_request(self)
                status=health_ingest.accept(headers,body)
            except Reject as exc:status=exc.status
            except (OSError,sqlite3.Error):status=503
            reply(self,status)
        def do_GET(self):
            if self.path == "/atlas":
                body = Path(__file__).with_name("atlas.html").read_bytes()
                code, mime = 200, "text/html; charset=utf-8"
            elif self.path == "/api/atlas":
                from .continuity import project
                with state.lock:
                    cached = state.continuity
                summary = project(cached, state.snapshot(include_device_health=False), time.time())
                body = json.dumps(summary, allow_nan=False).encode()
                code, mime = 200, "application/json"
            elif self.path in ("/","/watchtower"):
                body = Path(__file__).with_name("watchtower.html").read_bytes()
                code, mime = 200,"text/html; charset=utf-8"
            elif self.path in ("/healthz","/status","/api/watchtower"):
                snap = state.snapshot()
                code = 503 if self.path=="/healthz" and not snap["ok"] else 200
                body,mime = json.dumps(snap,allow_nan=False).encode(),"application/json"
            else:
                self.send_error(404)
                return
            self.send_response(code)
            self.send_header("Content-Type",mime)
            self.send_header("Content-Length",str(len(body)))
            self.send_header("Cache-Control","no-store")
            self.send_header("X-Content-Type-Options","nosniff")
            self.end_headers()
            self.wfile.write(body)
        def log_message(self,*args):
            pass
    class Server(ThreadingHTTPServer):
        address_family = __import__("socket").AF_INET6 if ipaddress.ip_address(bind).version==6 else __import__("socket").AF_INET
    return Server((check_bind(bind),port),Handler)


def run_supervised(cfg, once=False):
    from .service import db_path, targets_from
    names,journals = validate(cfg)
    response_deadline = float(cfg.get("nexus", {}).get("response_deadline_s", 15))
    if not math.isfinite(response_deadline) or not 1 <= response_deadline <= 45:
        raise ValueError("response_deadline_s must be between 1 and 45 seconds")
    targets = targets_from(cfg)
    ttl = {t.sentinel.name:max(75,t.poll_seconds*2+10) for t in targets}
    path = db_path(cfg)
    from .storage_budget import Budget
    budget = Budget(cfg.get("storage", {}))
    ch = Chronicle(path)
    try:
        if budget.enabled:
            budget.initialize(ch.db)
            budget.enforce(ch.db)
    finally:
        ch.close()
    stop, failed, state = threading.Event(), threading.Event(), State()
    threads = []
    completed = []
    initial_inputs = []
    snapshot_ready = threading.Event()
    def spawn(name,limit,work):
        state.beat(name,"starting",limit)
        done = threading.Event()
        def runner():
            try:
                with_connection = Chronicle(path)
                try:
                    work(with_connection,lambda phase="running":state.beat(name,phase,limit))
                finally:
                    with_connection.close()
            except Exception as exc:
                log.exception("worker %s failed",name)
                state.beat(name,"failed",limit,type(exc).__name__)
                failed.set(); stop.set()
            finally:
                done.set()
        t = threading.Thread(target=runner,name=name,daemon=True)
        threads.append(t); completed.append(done); t.start()
        return done
    def observation(target):
        def work(ch,beat):
            admit=lambda:budget.admit(ch.db,path,"observe:"+target.sentinel.name)
            obs = Observer(ch,[target],clock=time.monotonic,sleep=stop.wait,
                           deadline=response_deadline,stopping=stop.is_set,admit=admit)
            while not stop.is_set():
                if not admit():
                    beat("storage_paused")
                    if once: return
                    stop.wait(5)
                    continue
                beat("observing"); obs.tick(); beat()
                if once:
                    return
                stop.wait(1)
        return work
    def history(ch,beat):
        next_prune=0.0
        next_health_prune=0.0
        while not stop.is_set():
            beat()
            if budget.enabled:
                budget.enforce(ch.db)
                budget.checkpoint(ch.db,path)
            admit=lambda:budget.admit(ch.db,path,"history")
            if admit():
                for source,filename,kind in journals:
                    if not admit():break
                    if kind=="ble":
                        import_ble(ch,filename,source,admit=admit)
                    else:
                        centinel.ingest(ch,filename,source,admit=admit)
            else:
                beat("storage_paused")
            if time.monotonic()>=next_health_prune and cfg.get("health_ingest",{}).get("enabled",False):
                # Expire history even when devices are offline or admission
                # is paused. Replay high-water marks are never pruned.
                from .ingest_health import HealthStore
                h=HealthStore(path.with_name("device-health.sqlite"))
                try:
                    n=h.prune(limit=500)
                    if budget.enabled:budget.checkpoint(h.db,path)
                    else:h.db.execute("PRAGMA wal_checkpoint(PASSIVE)").fetchone()
                finally:h.close()
                next_health_prune=time.monotonic()+(2 if n>=500 else 60)
            if time.monotonic()>=next_prune:
                removed=ch.prune(float(cfg["nexus"]["retention_days"]),batch=500)
                # Continue aged-row cleanup over successive bounded ticks.
                next_prune=time.monotonic()+(2 if removed>=500 else 3600)
            if once:
                return
            stop.wait(2)
    def snapshots(ch,beat):
        from .continuity import history
        next_history = 0.0
        if once:
            for event in initial_inputs:
                while not event.wait(0.1):
                    if stop.is_set():
                        return
                    beat("waiting_for_inputs")
        while not stop.is_set():
            beat(); view=watchtower(ch,names,ttl)
            view["chronicle"]=ch.stats()
            hi=cfg.get("health_ingest",{})
            if hi.get("enabled",False):
                from .health_view import health_view
                view["device_health"]=health_view(path.with_name("device-health.sqlite"),hi.get("key_files",{}).keys())
            if budget.enabled:
                view["storage"]=budget.status(ch.db,path)
            cache = None
            if time.monotonic() >= next_history:
                wall = time.time()
                try:
                    cache = (wall, {n: history(ch.db, n, ttl[n], wall) for n in sorted(ttl)})
                except sqlite3.Error:
                    log.exception("Continuity unavailable, retaining prior history")
                next_history = time.monotonic() + 30
            state.set_view(view, cache)
            snapshot_ready.set()
            if once:
                return
            stop.wait(2)
    def mqtt_worker(ch,beat):
        import os
        c=make_paho_client(cfg["mqtt"],client_id=f"nexus-{os.uname().nodename}")
        pub=Publisher(ch,c,__version__,sorted(names),ack_timeout=2,versioned=cfg["mqtt"].get("versioned_topics",False))
        c.on_connect,c.on_disconnect=pub.on_connect,pub.on_disconnect
        c.connect_async(cfg["mqtt"].get("host","127.0.0.1"),int(cfg["mqtt"].get("port",1883)),keepalive=30)
        c.loop_start()
        due=0.0
        try:
            if once:
                while not snapshot_ready.wait(0.1):
                    if stop.is_set():
                        return
                    beat("waiting_for_snapshot")
                deadline=time.monotonic()+5
                while not pub.connected and time.monotonic()<deadline and not stop.wait(0.1):
                    beat("connecting")
                if not pub.connected and not stop.is_set():
                    log.error("one-shot MQTT connection unavailable; outbox retained")
                    failed.set()
                    return
            while not stop.is_set():
                beat("connected" if pub.connected else "disconnected")
                pub.flush(limit=50,budget_s=4.0)
                if pub.connected and time.monotonic()>=due:
                    published = pub._send(TOPIC,json.dumps(state.snapshot(include_device_health=False),allow_nan=False).encode(),retain=True)
                    if once and not published:
                        log.error("one-shot WATCHTOWER publish unacknowledged")
                        failed.set()
                    due=time.monotonic()+10
                if once:
                    if ch.unpublished_observations(1) or ch.unpublished_jobs(1):
                        log.warning("one-shot MQTT drain incomplete; pending rows retained")
                        failed.set()
                    return
                stop.wait(1)
        finally:
            if pub.connected:
                pub._send("night-heron/nexus/status",json.dumps({"state":"offline","version":__version__}).encode(),retain=True)
            c.disconnect(); c.loop_stop()
    health_ingest=None
    if cfg.get("health_ingest",{}).get("enabled",False):
        from .health_handoff import CoreHealth,load_keys
        def health_admit():
            if not budget.enabled:return True
            gate=Chronicle(path)
            try:return budget.admit(gate.db,path,"health")
            finally:gate.close()
        health_ingest=CoreHealth(path.with_name("device-health.sqlite"),load_keys(cfg["health_ingest"]["key_files"]),admit=health_admit)
    srv=http_server(state,cfg["health"]["bind"],int(cfg["health"]["port"]),health_ingest)
    for sig in (signal.SIGTERM,signal.SIGINT):
        signal.signal(sig,lambda *_:stop.set())
    server_thread=threading.Thread(target=srv.serve_forever,daemon=True,name="watchtower")
    server_thread.start()
    try:
        for t in targets:
            initial_inputs.append(spawn("observe:"+t.sentinel.name,180,observation(t)))
        initial_inputs.append(spawn("history",30,history))
        spawn("snapshot",30,snapshots)
        if cfg.get("mqtt",{}).get("enabled"):
            spawn("mqtt",30,mqtt_worker)
        while not stop.wait(0.1 if once else 1):
            if once and all(event.is_set() for event in completed):
                break
    finally:
        stop.set()
        srv.shutdown(); srv.server_close()
        deadline=time.monotonic()+50
        for t in threads:
            t.join(max(0,deadline-time.monotonic()))
        if any(t.is_alive() for t in threads):
            log.error("worker shutdown exceeded 50 seconds")
            failed.set()
    return int(failed.is_set())
