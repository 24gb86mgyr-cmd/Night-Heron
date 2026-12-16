import sys
import threading
import time
import unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from nh_nexus.fourcast import AsyncWeather,Pending,Weather,build_record
from test_fourcast import POINT,FC,HR,AL

class TestAsync(unittest.TestCase):
    def test_cold_cache_dedup_and_age(self):
        gate=threading.Event()
        seen=[]
        class Fake:
            def resolve(self,q):return (q["zip"][0],"F",0,0)
            def query(self,q):
                seen.append(q)
                gate.wait(2)
                return build_record(q["zip"][0],POINT,FC,HR,AL,0,0)
        now=[100.]
        cache=AsyncWeather(Fake(),clock=lambda:now[0])
        q={"zip":["02129"]}
        try:
            for _ in range(10):
                with self.assertRaises(Pending):cache.query(q)
            with self.assertRaises(Pending):cache.query({"zip":["11111"]})
            gate.set()
            until=time.monotonic()+2
            while cache.inflight is not None and time.monotonic()<until:time.sleep(.01)
            self.assertEqual(len(seen),1)
            self.assertIn("A=0",cache.query(q))
            now[0]+=301
            self.assertIn("Q STALE|0|301",cache.query(q))
        finally:gate.set()
    def test_old_alerts_removed(self):
        s=build_record("02129",POINT,FC,HR,{"features":[{"properties":{"event":"Test","expires":"2026-12-15"}}]},0,0)
        old=AsyncWeather.aged(s,901)
        self.assertIn("Q UNKNOWN|-1|-1",old)
        self.assertNotIn("\nW ",old)
        self.assertIsNone(AsyncWeather.aged(s,10801))

    def test_configuration_cannot_restore_blocking_fetch(self):
        from nh_nexus.fourcast import configured_weather
        for setting in ({},{"async_cache":False},{"async_cache":True}):
            self.assertIsInstance(configured_weather({"contact":"unit-test-only",**setting}),AsyncWeather)
        with self.assertRaises(ValueError):
            configured_weather({"contact":""})

    def test_real_unreachable_proxy_preserves_singleflight(self):
        import socket
        import urllib.request
        from nh_nexus.fourcast import Fetcher,Redirect
        # Real socket failure, no request to the live NWS service.
        with socket.socket() as dead:
            dead.bind(("127.0.0.1",0))
            proxy="http://127.0.0.1:"+str(dead.getsockname()[1])
            f=Fetcher("unit-test-only")
            f.opener=urllib.request.build_opener(urllib.request.ProxyHandler({"https":proxy}),Redirect())
            w=AsyncWeather(Weather({},f))
            q={"lat":["0"],"lon":["0"]}
            with self.assertRaises(Pending):w.query(q)
            until=time.monotonic()+10
            while w.inflight is not None and time.monotonic()<until:time.sleep(.01)
            self.assertIsNone(w.inflight)
            self.assertGreater(w.fail_until,time.monotonic())
            self.assertEqual(len(w.rows),0)
            with self.assertRaises(Pending):w.query(q)
            self.assertIsNone(w.inflight)
