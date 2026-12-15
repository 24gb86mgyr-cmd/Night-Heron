import hashlib
import hmac
import json
import tempfile
import threading
import time
import unittest
import urllib.error
import urllib.request
import sqlite3
from pathlib import Path
from nh_nexus.convergence import State,http_server
from nh_nexus.fourcast import make_server
from nh_nexus.health_http import CoreHealth,Handoff
from nh_nexus.ingest_health import canonical
from nh_nexus.weather_worker import WeatherWorker,Pending

class Gateway(unittest.TestCase):
    def test_signed_handoff(self):
        key=b"k"*32
        device="phosphor-adv"
        now=1800000000
        record={"schema":"NH-HEALTH-1","device":device,"boot_id":"a"*32,"seq":1,
                "fw":"R03.9.0","uptime_s":42,"reset_reason":"POWERON","heap_min_free":42000,
                "battery":{"available":False},"charge":"UNKNOWN","power_profile":"ECO",
                "radio":{"profile":"OFF","tx":0,"rx":0,"cad_busy":0,"faults":0},
                "gnss":{"sats_seen":0,"cno_max_dbhz":0},"dropped":0}
        with tempfile.TemporaryDirectory() as tmp:
            path=Path(tmp)/"health.sqlite"
            accept=CoreHealth(path,{device:key},clock=lambda:now,clock_ok=lambda:True)
            with http_server(State(),"127.0.0.1",0,accept) as core:
                class Fake:
                    def query(self,q):return "4C2 TEST\nE\n"
                with make_server("127.0.0.1",0,[],Fake(),Handoff("127.0.0.1",core.server_port)) as gate:
                    threads=[threading.Thread(target=s.serve_forever,daemon=True) for s in (core,gate)]
                    for t in threads:t.start()
                    def post(body,bad=False):
                        ts=str(now)
                        sig="sha256="+hmac.new(key,canonical(device,ts,body),hashlib.sha256).hexdigest()
                        req=urllib.request.Request(f"http://127.0.0.1:{gate.server_port}/v1/health",body,
                            {"X-NH-Device":device,"X-NH-Ts":ts,"X-NH-Sig":"sha256="+"0"*64 if bad else sig})
                        try:
                            with urllib.request.urlopen(req,timeout=5) as r:return r.status
                        except urllib.error.HTTPError as e:return e.code
                    try:
                        body=json.dumps(record).encode()
                        self.assertEqual(post(body,True),401)
                        self.assertEqual(post(body),204)
                        self.assertEqual(post(body),200)
                        record["dropped"]=1
                        self.assertEqual(post(json.dumps(record).encode()),409)
                        self.assertEqual(post(b"x"*2049),413)
                        with sqlite3.connect(path) as db:
                            self.assertEqual(db.execute("SELECT COUNT(*) FROM device_health").fetchone()[0],1)
                    finally:
                        for s in (gate,core):s.shutdown()
                        for t in threads:t.join()
    def test_singleflight_and_age(self):
        started,release=threading.Event(),threading.Event()
        calls=[]
        class Fake:
            def query(self,q):
                calls.append(q);started.set();release.wait(2)
                return "4C2 Z=02129 G=BOX/1,2 L=Boston,MA A=0 U=F S=FRESH\nN 40|N 5 mph|Clear\nQ OK|0|0\nE\n"
        w=WeatherWorker(Fake())
        q={"zip":["02129"]}
        try:
            with self.assertRaises(Pending):w.query(q)
            self.assertTrue(started.wait(1))
            for _ in range(8):
                with self.assertRaises(Pending):w.query(q)
            self.assertEqual(len(calls),1)
        finally:release.set()
        end=time.monotonic()+2
        while w.active and time.monotonic()<end:time.sleep(.01)
        self.assertIn("A=0",w.query(q))
        self.assertIn("Q STALE|0|301",w.age(w.query(q),301))
        self.assertIn("Q UNKNOWN|-1|-1",w.age(w.query(q),901))
        with self.assertRaises(ValueError):w.age(w.query(q),10801)
    def test_http_pending(self):
        class Fake:
            def query(self,q):raise Pending()
        with make_server("127.0.0.1",0,[],Fake()) as srv:
            t=threading.Thread(target=srv.serve_forever,daemon=True);t.start()
            try:
                with self.assertRaises(urllib.error.HTTPError) as e:
                    urllib.request.urlopen(f"http://127.0.0.1:{srv.server_port}/v1/4cast?zip=02129",timeout=2)
                self.assertEqual(e.exception.code,503)
                self.assertEqual(e.exception.headers["Retry-After"],"2")
            finally:srv.shutdown();t.join()
