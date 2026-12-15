import json
import sqlite3
import sys
import tempfile
import threading
import time
import unittest
import urllib.request
from pathlib import Path

sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from nh_nexus.chronicle import Chronicle
from nh_nexus.convergence import State,watchtower,validate,http_server,import_ble
from nh_nexus.ble_collector import decode
from nh_nexus.observer import Observer,Target
from nh_nexus.fabric import Sentinel
from nh_nexus.nhmesh import Reply
from nh_nexus.publisher import Publisher,T_SENTINEL_STATUS
from test_nexus import FakeMqtt


class TestConvergence(unittest.TestCase):
    def setUp(self):
        self.tmp=tempfile.TemporaryDirectory()
        self.ch=Chronicle(Path(self.tmp.name)/"c.sqlite")
    def tearDown(self):
        self.ch.close()
        self.tmp.cleanup()
    def test_boot_and_transport_isolation(self):
        def records(boot,seq,heap):
            return [{"v":1,"t":"hdr","op":"status","ok":True,"boot":boot,"seq":seq,"up":1000},
                    {"t":"status","heap":heap}]
        self.ch.record("node","MESH STATUS",records("aaaaaaaa",1,100),100)
        self.ch.record("node","MESH CAPS",[{"v":1,"t":"hdr","op":"caps","ok":True,"boot":"bbbbbbbb","seq":1},
                                          {"t":"caps","schema":1,"features":"th.scan"}],110)
        self.assertNotIn("status",self.ch.latest("node"))
        self.assertNotIn("mesh_tcp",watchtower(self.ch,{"node"},{},111)["nodes"]["node"]["channels"])
        self.ch.record("node","MESH STATUS",records("bbbbbbbb",2,200),112)
        self.ch.add_telemetry("node","ble:"+"c"*32,1,115,decode(bytes.fromhex("01050800d7000000"),-35))
        self.ch.add_telemetry("node","d"*32,1,116,{"uptime_s":6,"heap_free":123})
        channels=watchtower(self.ch,{"node"},{},160)["nodes"]["node"]["channels"]
        self.assertEqual(channels["mesh_tcp"]["data"]["heap"],200)
        self.assertEqual(channels["ble"]["device_uptime_ms"],215000)
        self.assertIsNone(channels["ble"]["boot_id"])
        self.assertEqual(channels["centinel_udp"]["boot_id"],"d"*32)
        self.assertEqual(channels["centinel_udp"]["freshness"],"fresh")
        self.assertEqual(watchtower(self.ch,{"node"},{},200)["nodes"]["node"]["channels"]["centinel_udp"]["freshness"],"stale")
    def test_multi_node_retained(self):
        for n in ("a","b"):
            self.ch.record(n,"MESH STATUS",[{"v":1,"t":"hdr","boot":"aaaaaaaa","seq":1,"op":"status","ok":True}])
        mq=FakeMqtt()
        p=Publisher(self.ch,mq,"0.2.0",["a","b"])
        p.on_connect(mq,None,None,0);p.flush()
        statuses=[x[1] for x in mq.published if x[0]==T_SENTINEL_STATUS]
        self.assertEqual(len(statuses),1)
        self.assertEqual(set(statuses[0]["nodes"]),{"a","b"})
    def test_single_and_empty_retained_schema(self):
        for names in (["a"], []):
            mq=FakeMqtt()
            p=Publisher(self.ch,mq,"0.3.0",names)
            p.on_connect(mq,None,None,0)
            p.flush()
            status=[x[1] for x in mq.published if x[0]==T_SENTINEL_STATUS][-1]
            self.assertEqual(status["schema"],"NH-STATUS-AGGREGATE-1")
            self.assertEqual(set(status["nodes"]),set(names))

    def test_budget_leaves_unacknowledged_rows(self):
        self.ch.record("a","MESH STATUS",[{"v":1,"t":"hdr","op":"status","boot":"aaaaaaaa","seq":1,"ok":True}])
        mq=FakeMqtt()
        p=Publisher(self.ch,mq,"0.3.0",["a"])
        p.on_connect(mq,None,None,0)
        self.assertEqual(p.flush(budget_s=0),0)
        self.assertEqual(self.ch.stats()["unpublished"],1)
        mq.ack=False
        p.flush(budget_s=4)
        self.assertEqual(self.ch.stats()["unpublished"],1)
        mq.ack=True
        p.flush(budget_s=4)
        self.assertEqual(self.ch.stats()["unpublished"],0)

    def test_supervised_once_imports_ble(self):
        from nh_nexus.service import run
        p=Path(self.tmp.name)/"journal.sqlite"
        with sqlite3.connect(p) as db:
            db.execute("CREATE TABLE telemetry(boot,seq,received,sample)")
            db.execute("INSERT INTO telemetry VALUES(?,?,?,?)",("ble:"+"a"*32,1,time.time(),
                json.dumps(decode(bytes.fromhex("01050800d7000000"),-35))))
        cfg={"nexus":{"state_dir":str(Path(self.tmp.name)/"state"),"retention_days":90},
             "health":{"bind":"127.0.0.1","port":0},
             "ble_journal":[{"source":"node","path":str(p)}]}
        self.assertEqual(run(cfg,once=True),0)
        ch=Chronicle(Path(cfg["nexus"]["state_dir"])/"chronicle.sqlite")
        try:
            self.assertEqual(ch.stats()["telemetry"],1)
        finally:
            ch.close()
        for value in (0,46,float("nan"),float("inf")):
            with self.subTest(deadline=value):
                cfg["nexus"]["response_deadline_s"]=value
                with self.assertRaises(ValueError):
                    run(cfg,once=True)

    def test_explicit_enrollment(self):
        with self.assertRaises(ValueError):
            validate({"sentinel":[{"name":"a","host":"x"},{"name":"a","host":"y"}]})
        with self.assertRaises(ValueError):
            validate({"sentinel":[{"name":"a","host":"x"},{"name":"b","host":"x"}]})
        self.assertEqual(validate({"sentinel":[{"name":"a","host":"x"}]})[0],{"a"})
    def test_legacy_capability_fallback(self):
        replies={"MESH CAPS":["UNKNOWN"],"VERSION":["ESP32-C5 BRIDGE VERSION: v7.1.1"],"PING":["PONG FROM ESP32-C5"]}
        seen=[]
        def request(host,command,port,deadline):
            seen.append(command);return Reply("12345678",replies[command],10)
        target=Target(Sentinel("legacy","example"))
        obs=Observer(self.ch,[target],request=request)
        self.assertTrue(obs.poll(target))
        self.assertEqual(seen,["MESH CAPS","VERSION","PING"])
        self.assertIsNone(target.proto)
        self.assertEqual(watchtower(self.ch,{"legacy"},{})["nodes"]["legacy"]["channels"]["legacy_tcp"]["data"]["firmware"],"v7.1.1")
    def test_http_independent_and_stale(self):
        state=State();state.beat("slow","observing",-1)
        srv=http_server(state,"127.0.0.1",0)
        t=threading.Thread(target=srv.serve_forever,daemon=True);t.start()
        try:
            with urllib.request.urlopen("http://127.0.0.1:%d/api/watchtower"%srv.server_address[1],timeout=2) as r:
                self.assertFalse(json.load(r)["ok"])
            with self.assertRaises(urllib.error.HTTPError) as e:
                urllib.request.urlopen("http://127.0.0.1:%d/healthz"%srv.server_address[1],timeout=2)
            self.assertEqual(e.exception.code,503)
        finally:
            srv.shutdown();srv.server_close();t.join()
    def test_ble_journal_deduplicates(self):
        p=Path(self.tmp.name)/"ble.sqlite"
        with sqlite3.connect(p) as db:
            db.execute("CREATE TABLE telemetry(boot,seq,received,sample)")
            db.execute("INSERT INTO telemetry VALUES(?,?,?,?)",("ble:"+"a"*32,1,time.time(),
                json.dumps(decode(bytes.fromhex("01050800d7000000"),-35))))
        self.assertEqual(import_ble(self.ch,p,"node"),1)
        self.assertEqual(import_ble(self.ch,p,"node"),0)
        self.assertIsNone(decode(b"bad",0))

if __name__=="__main__":
    unittest.main()
