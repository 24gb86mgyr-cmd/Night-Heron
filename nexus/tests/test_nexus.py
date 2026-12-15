"""NEXUS tests. The fake SENTINEL below is a labeled protocol fixture that
frames replies exactly like the firmware (@C5 BEGIN/END, NH-MESH header first);
it is not a radio and its records are fixtures."""
import json
import os
import socket
import sqlite3
import sys
import tempfile
import threading
import time
import unittest
import urllib.error
import urllib.request
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))

from nh_nexus import centinel, nhmesh  # noqa: E402
from nh_nexus.chronicle import Chronicle, sanitize  # noqa: E402
from nh_nexus.fabric import Refused, Sentinel  # noqa: E402
from nh_nexus.observer import Observer, ScheduledJob, Target  # noqa: E402
from nh_nexus.publisher import T_JOBS, T_NEXUS_STATUS, T_OBSERVATIONS, T_SENTINEL_STATUS, Publisher  # noqa: E402
from nh_nexus.service import Health, check_bind, load_config, run  # noqa: E402

REPO = HERE.parents[1]


class FakeC5(threading.Thread):
    def __init__(self, profile="zigbee", delay=0.0):
        super().__init__(daemon=True)
        self.delay = delay
        self.sock = socket.socket()
        self.sock.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        self.sock.bind(("127.0.0.1", 0))
        self.sock.listen(8)
        self.port = self.sock.getsockname()[1]
        self.profile, self.boot, self.seq, self.polls, self.seen = profile, "9f3a12bc", 0, 0, []

    def hdr(self, op, ok=True, code="OK", detail=None):
        self.seq += 1
        h = {"v": 1, "t": "hdr", "op": op, "ok": ok, "code": code, "boot": self.boot, "seq": self.seq,
             "up": 5000 + self.seq * 100, "fw": "v8.0.0-mesh-" + self.profile, "profile": self.profile}
        if detail:
            h["detail"] = detail
        return h

    def answer(self, cmd):
        proto = {"zigbee": "zb", "thread": "th"}.get(self.profile, "none")
        if cmd == "MESH CAPS":
            return [self.hdr("caps"), {"t": "caps", "schema": 1, "profile": self.profile, "boot": self.boot, "proto": proto,
                                       "features": "zb.scan", "auth": "hmac-sha256-64", "key": True, "ctr": 0}]
        if cmd == "MESH STATUS":
            return [self.hdr("status"), {"t": "status", "gov": "READY", "owner": "NONE", "heap": 150000},
                    {"t": "zb.state", "stack": "ready", "net": "formed", "ch": 15, "pan": "0x1a2b",
                     "network_key": "SHOULD-NEVER-BE-STORED"}]
        if cmd == "MESH START ZB SCAN":
            self.polls = 0
            return [self.hdr("start"), {"t": "job", "job": self.boot + "-1", "op": "zb.scan", "state": "running",
                                        "code": "OK", "records": 0, "pages": 0, "mut": False}]
        if cmd.startswith("MESH POLL "):
            self.polls += 1
            done = self.polls >= 2
            return [self.hdr("poll"), {"t": "job", "job": self.boot + "-1", "op": "zb.scan",
                                       "state": "done" if done else "running", "code": "OK",
                                       "records": 1 if done else 0, "pages": 1 if done else 0, "mut": False}]
        if cmd.startswith("MESH PAGE "):
            return [self.hdr("page"), {"t": "job", "job": self.boot + "-1", "op": "zb.scan", "state": "done", "code": "OK",
                                       "records": 1, "pages": 1}, {"t": "zb.net", "ch": 15, "pan": "0x1a2b", "rssi": -60},
                    {"t": "page", "page": 1, "pages": 1, "total": 1}]
        return [self.hdr("?", False, "INVALID", "unknown")]

    def run(self):
        while True:
            try:
                c, _ = self.sock.accept()
            except OSError:
                return
            with c:
                line = c.makefile().readline().strip()
                rid, cmd = line[4:12], line[13:]
                self.seen.append(cmd)
                time.sleep(self.delay)  # a slow C5 (or a long radio job)
                body = "\n".join(json.dumps(r, separators=(",", ":")) for r in self.answer(cmd))
                c.sendall(f"ESP32-C5 READY\n@C5 BEGIN {rid}\n{body}\n@C5 END {rid}\n".encode())

    def close(self):
        self.sock.close()


class FakeInfo:
    def __init__(self, ok):
        self.ok = ok

    def wait_for_publish(self, timeout):
        pass

    def is_published(self):
        return self.ok


class FakeMqtt:
    def __init__(self):
        self.published, self.will, self.ack = [], None, True

    def will_set(self, topic, payload, qos, retain):
        self.will = (topic, json.loads(payload), qos, retain)

    def publish(self, topic, payload, qos=0, retain=False):
        self.published.append((topic, json.loads(payload), qos, retain))
        return FakeInfo(self.ack)


class Base(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.dir = Path(self.tmp.name)
        self.ch = Chronicle(self.dir / "c.sqlite")

    def tearDown(self):
        self.ch.close()
        self.tmp.cleanup()


class TestVendoredClient(unittest.TestCase):
    def test_identical_to_firmware_tool(self):
        a = (REPO / "firmware/c5/tools/nh_mesh.py").read_bytes()
        b = (HERE.parent / "nh_nexus/nhmesh.py").read_bytes()
        self.assertEqual(a, b, "nexus/nh_nexus/nhmesh.py must be a byte copy of firmware/c5/tools/nh_mesh.py")


class TestChronicle(Base):
    REC = [{"v": 1, "t": "hdr", "op": "status", "ok": True, "code": "OK", "boot": "9F3A12BC", "seq": 7, "up": 123456,
            "fw": "v8.0.0-mesh-zigbee", "profile": "zigbee"},
           {"t": "caps", "key": True, "ctr": 3}, {"t": "x", "pskc": "deadbeef", "nested": {"password": "p", "n": 1}}]

    def test_migrate_idempotent(self):
        self.assertEqual(self.ch.version(), 1)
        self.assertEqual(self.ch.migrate(), 1)
        mode = self.ch.db.execute("PRAGMA journal_mode").fetchone()[0]
        self.assertEqual(mode, "wal")

    def test_dedupe_clock_and_sanitize(self):
        self.assertTrue(self.ch.record("sentinel", "MESH STATUS", self.REC, received_at=1700000000.5))
        self.assertFalse(self.ch.record("sentinel", "MESH STATUS", self.REC, received_at=1700000099.0))
        self.assertTrue(self.ch.record("other", "MESH STATUS", self.REC))  # same boot/seq, different source
        row = self.ch.db.execute("SELECT boot_id,received_at,mcu_uptime_ms,records FROM observations WHERE source='sentinel'").fetchone()
        self.assertEqual(row[:3], ("9f3a12bc", 1700000000.5, 123456))
        recs = json.loads(row[3])
        self.assertEqual(recs[0], {"t": "caps", "key": True, "ctr": 3})  # presence boolean kept
        self.assertEqual(recs[1], {"t": "x", "nested": {"n": 1}})  # secret strings dropped
        self.assertFalse(self.ch.record("s", "MESH CAPS", [{"t": "caps"}]))  # no header: not an observation

    def test_job_upsert_republishes_on_change(self):
        hdr = dict(self.REC[0])
        job = {"t": "job", "job": "9f3a12bc-4", "op": "zb.scan", "state": "running", "code": "OK", "records": 0}
        self.ch.record("s", "MESH START ZB SCAN", [hdr, job])
        self.ch.mark_job_published("s", "9f3a12bc-4", "running", "OK")
        self.assertEqual(self.ch.unpublished_jobs(), [])
        hdr["seq"] = 8
        self.ch.record("s", "MESH POLL 9F3A12BC-4", [hdr, dict(job, state="done", records=2)])
        jobs = self.ch.unpublished_jobs()
        self.assertEqual((jobs[0]["state"], jobs[0]["records"]), ("done", 2))

    def test_export_restore_round_trip(self):
        for seq in range(1, 6):
            self.ch.record("sentinel", "MESH STATUS", [dict(self.REC[0], seq=seq)] + self.REC[1:], received_at=1000 + seq)
        self.ch.add_telemetry("centinel", "a" * 32, 1, 1001.0, {"heap_free": 1, "password": "x"})
        out = self.dir / "export.jsonl"
        self.assertEqual(self.ch.export(out), 6)
        text = out.read_text()
        self.assertNotIn("deadbeef", text)
        self.assertNotIn('"password"', text)
        fresh = Chronicle(self.dir / "restored.sqlite")
        try:
            self.assertEqual(fresh.restore(out), (6, 0))
            self.assertEqual(fresh.restore(out), (0, 6))
            self.assertEqual(fresh.stats()["observations"], 5)
            self.assertEqual(fresh.unpublished_observations(), [])  # restored history is not re-sent
            r = fresh.db.execute("SELECT received_at,mcu_uptime_ms FROM observations WHERE sequence=3").fetchone()
            self.assertEqual(r, (1003, 123456))
        finally:
            fresh.close()
        self.ch.backup(self.dir / "backup.sqlite")
        b = sqlite3.connect(self.dir / "backup.sqlite")
        self.assertEqual(b.execute("SELECT COUNT(*) FROM observations").fetchone()[0], 5)
        b.close()

    def test_retention_keeps_unpublished(self):
        now = time.time()
        self.ch.record("s", "MESH STATUS", [dict(self.REC[0], seq=1)], received_at=now - 200 * 86400)
        self.ch.record("s", "MESH STATUS", [dict(self.REC[0], seq=2)], received_at=now - 200 * 86400)
        self.ch.mark_observation_published(1)
        self.assertEqual(self.ch.prune(90), 1)
        self.assertEqual(self.ch.stats()["observations"], 1)


class TestObserver(Base):
    def test_poll_job_and_transport_errors(self):
        c5 = FakeC5()
        c5.start()
        t = Target(Sentinel("sentinel", "127.0.0.1", c5.port), 30, [ScheduledJob("MESH START ZB SCAN", 600)])
        clock = [1000.0]
        obs = Observer(self.ch, [t], clock=lambda: clock[0], sleep=lambda s: clock.__setitem__(0, clock[0] + s))
        self.assertEqual(obs.tick(), 1)
        self.assertEqual(c5.seen, ["MESH CAPS", "MESH STATUS", "MESH START ZB SCAN", "MESH POLL 9F3A12BC-1",
                                   "MESH POLL 9F3A12BC-1", "MESH PAGE 9F3A12BC-1 1"])
        st = self.ch.stats()
        self.assertEqual((st["observations"], st["jobs"]), (6, 1))
        self.assertNotIn("SHOULD-NEVER", json.dumps([o["records"] for o in self.ch.unpublished_observations(50)]))
        job = self.ch.unpublished_jobs()[0]
        self.assertEqual((job["token"], job["state"], job["records"]), ("9f3a12bc-1", "done", 1))
        self.assertEqual(obs.tick(), 0)  # bounded schedule: nothing due yet
        c5.close()
        clock[0] += 31
        self.assertEqual(obs.tick(), 1)  # C5 gone: transport event, not silence
        self.assertEqual(self.ch.stats()["transport_events"], 1)
        self.assertFalse(t.sentinel.backoff.ready(clock[0]))
        self.assertIn("last_transport_error", self.ch.latest("sentinel"))

    def test_wrong_profile_job_skipped(self):
        c5 = FakeC5(profile="thread")
        c5.start()
        t = Target(Sentinel("s", "127.0.0.1", c5.port), 30, [ScheduledJob("MESH START ZB SCAN", 600)])
        Observer(self.ch, [t]).tick()
        self.assertNotIn("MESH START ZB SCAN", c5.seen)
        c5.close()

    def test_read_only(self):
        s = Sentinel("s", "127.0.0.1", 9)
        for cmd in ("MESH X 1 0123456789ABCDEF ZB PERMIT 60", "ZB LEAVE", "MESH DO ZB CLOSE", "TH DATASET SET 00",
                    "KEY GEN", "MESH START ZB SCAN\nZB LEAVE"):
            with self.assertRaises(Refused):
                s.call(cmd)


class TestPublisher(Base):
    def test_topics_qos_retain_and_outbox(self):
        hdr = dict(TestChronicle.REC[0])
        self.ch.record("sentinel", "MESH STATUS", [hdr, {"t": "status", "gov": "READY"}])
        self.ch.record("sentinel", "MESH START ZB SCAN", [dict(hdr, seq=8), {"t": "job", "job": "9f3a12bc-1", "state": "running", "code": "OK"}])
        mq = FakeMqtt()
        pub = Publisher(self.ch, mq, "0.1.0", ["sentinel"])
        self.assertEqual(mq.will, (T_NEXUS_STATUS, {"state": "offline", "version": "0.1.0"}, 1, True))
        self.assertEqual(pub.flush(), 0)  # not connected: nothing leaves, nothing is marked
        pub.on_connect(mq, None, None, 0)
        self.assertEqual(mq.published[0][0], T_NEXUS_STATUS)
        self.assertTrue(mq.published[0][3])
        mq.ack = False  # broker does not acknowledge: rows stay in the outbox
        pub.flush()
        self.assertEqual(self.ch.stats()["unpublished"], 2)
        mq.ack = True
        mq.published.clear()
        self.assertEqual(pub.flush(), 4)
        topics = [(t, q, r) for t, _, q, r in mq.published]
        self.assertEqual(topics, [(T_SENTINEL_STATUS, 1, True), (T_OBSERVATIONS, 1, False), (T_OBSERVATIONS, 1, False),
                                  (T_JOBS, 1, False)])
        obs = mq.published[1][1]
        self.assertEqual((obs["source"], obs["boot_id"], obs["sequence"]), ("sentinel", "9f3a12bc", 7))
        self.assertIn("received_at", obs)
        self.assertEqual(pub.flush(), 0)  # nothing new; retained status not repeated
        status = mq.published[0][1]
        self.assertEqual((status["schema"], list(status["sources"])), ("NH-SENTINEL-STATUS-1", ["sentinel"]))

    def test_retained_status_covers_every_node(self):
        """Review finding: per-node retained publishes on one topic overwrote each other."""
        hdr = dict(TestChronicle.REC[0])
        self.ch.record("sentinel-a", "MESH STATUS", [hdr, {"t": "status", "gov": "READY"}])
        self.ch.record("sentinel-b", "MESH STATUS", [dict(hdr, boot="00c0ffee"), {"t": "status", "gov": "RUNNING"}])
        mq = FakeMqtt()
        pub = Publisher(self.ch, mq, "0.1.0", ["sentinel-a", "sentinel-b"])
        pub.on_connect(mq, None, None, 0)
        mq.published.clear()
        pub.flush()
        retained = [p for t, p, q, r in mq.published if t == T_SENTINEL_STATUS]
        self.assertEqual(len(retained), 1)
        self.assertEqual(retained[0]["sources"]["sentinel-a"]["status"]["gov"], "READY")
        self.assertEqual(retained[0]["sources"]["sentinel-b"]["status"]["gov"], "RUNNING")


class TestCentinel(Base):
    def test_ingest_receiver_journal(self):
        db = self.dir / "centinel-v8.sqlite"
        r = sqlite3.connect(db)
        # exact schema of Night-Heron-SENTINEL nexus/receiver.py
        r.execute("CREATE TABLE IF NOT EXISTS telemetry (boot TEXT, seq INTEGER, received REAL, sample TEXT, PRIMARY KEY(boot,seq))")
        for seq in (1, 2, 3):
            r.execute("INSERT INTO telemetry VALUES(?,?,?,?)", ("b" * 32, seq, 1700000000.0 + seq,
                                                                 json.dumps({"node": "CENTINEL", "sequence": seq})))
        r.commit()
        self.assertEqual(centinel.ingest(self.ch, str(db)), 3)
        self.assertEqual(centinel.ingest(self.ch, str(db)), 0)
        r.execute("INSERT INTO telemetry VALUES(?,?,?,?)", ("b" * 32, 4, 1700000004.0, "{}"))
        r.commit()
        r.close()
        self.assertEqual(centinel.ingest(self.ch, str(db)), 1)
        self.assertEqual(self.ch.stats()["telemetry"], 4)
        self.assertEqual(centinel.ingest(self.ch, str(self.dir / "missing.sqlite")), 0)


class TestService(Base):
    def test_bind_policy(self):
        for good in ("127.0.0.1", "10.0.0.67", "192.168.1.5", "::1"):
            self.assertEqual(check_bind(good), good)
        for bad in ("0.0.0.0", "8.8.8.8", "::"):
            with self.assertRaises(ValueError):
                check_bind(bad)

    def test_health_and_run_once(self):
        c5 = FakeC5()
        c5.start()
        cfg_path = self.dir / "nexus.toml"
        cfg_path.write_text(f'[nexus]\nstate_dir = "{self.dir / "state"}"\n[health]\nbind = "127.0.0.1"\nport = 0\n'
                            f'[[sentinel]]\nname = "sentinel"\nhost = "127.0.0.1"\nport = {c5.port}\npoll_seconds = 30\n')
        cfg = load_config(str(cfg_path))
        self.assertEqual(run(cfg, once=True), 0)
        ch = Chronicle(self.dir / "state" / "chronicle.sqlite")
        self.assertEqual(ch.stats()["observations"], 2)
        h = Health(self.dir / "state" / "chronicle.sqlite", None, time.time())
        h.beat("observer")
        h.beat("delivery")
        srv = h.serve("127.0.0.1", 0)
        try:
            with urllib.request.urlopen(f"http://127.0.0.1:{srv.server_address[1]}/healthz", timeout=5) as resp:
                body = json.load(resp)
            self.assertTrue(body["ok"])
            self.assertEqual(body["chronicle"]["observations"], 2)
            h.beats["observer"] -= 500  # observer silent for minutes: reported, not hidden
            with self.assertRaises(urllib.error.HTTPError) as e:
                urllib.request.urlopen(f"http://127.0.0.1:{srv.server_address[1]}/healthz", timeout=5)
            self.assertEqual(e.exception.code, 503)
            self.assertEqual(json.load(e.exception)["stalled"], ["observer"])
        finally:
            srv.shutdown()
            srv.server_close()
            h.close()
            ch.close()
            c5.close()

    def test_health_answers_while_c5_is_slow(self):
        """Review finding: the loop held the health lock across C5 requests."""
        c5 = FakeC5(delay=4.0)
        c5.start()
        port = socket.socket()
        port.bind(("127.0.0.1", 0))
        hp = port.getsockname()[1]
        port.close()
        cfg_path = self.dir / "slow.toml"
        cfg_path.write_text(f'[nexus]\nstate_dir = "{self.dir / "slow"}"\n[health]\nbind = "127.0.0.1"\nport = {hp}\n'
                            f'[[sentinel]]\nname = "sentinel"\nhost = "127.0.0.1"\nport = {c5.port}\npoll_seconds = 30\n')
        stop = threading.Event()
        t = threading.Thread(target=run, args=(load_config(str(cfg_path)),), kwargs={"stop": stop}, daemon=True)
        t.start()
        try:
            deadline = time.time() + 5
            while True:  # wait for the listener
                try:
                    socket.create_connection(("127.0.0.1", hp), timeout=0.2).close()
                    break
                except OSError:
                    self.assertLess(time.time(), deadline)
                    time.sleep(0.05)
            time.sleep(0.5)  # the observer is now inside a 4 s C5 request
            self.assertTrue(c5.seen, "observer should be mid-request")
            t0 = time.time()
            with urllib.request.urlopen(f"http://127.0.0.1:{hp}/healthz", timeout=5) as resp:
                body = json.load(resp)
            self.assertLess(time.time() - t0, 1.0, "health must not wait for the C5")
            self.assertTrue(body["ok"])
            self.assertEqual(set(body["heartbeat_age_s"]), {"observer", "delivery"})
        finally:
            stop.set()
            t.join(timeout=20)
            c5.close()


if __name__ == "__main__":
    unittest.main(verbosity=2)
