import hashlib
import hmac
import json
import sys
import tempfile
import threading
import unittest
import urllib.request
import urllib.error
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from nh_nexus.convergence import State,http_server
from nh_nexus.fourcast import make_server
from nh_nexus.health_handoff import CoreHealth
from nh_nexus.ingest_health import canonical
import time

class TestHandoff(unittest.TestCase):
    def test_signed_round_trip(self):
        with tempfile.TemporaryDirectory() as d:
            key=b"k"*32
            core=CoreHealth(Path(d)/"health.sqlite",{"phosphor-adv":key},clock_sync=lambda:True)
            class Fake:
                def query(self,q):return "4C2 TEST\nE\n"
            with http_server(State(),"127.0.0.1",0,core) as cs:
                with make_server("127.0.0.1",0,[],Fake(),cs.server_port) as gw:
                    threads=[threading.Thread(target=s.serve_forever,daemon=True) for s in (cs,gw)]
                    for t in threads:t.start()
                    try:
                        r={"schema":"NH-HEALTH-1","device":"phosphor-adv","boot_id":"a"*32,"seq":1,
                           "fw":"R03.9.0","uptime_s":42,"reset_reason":"POWERON","heap_min_free":42000,
                           "battery":{"available":False},"charge":"UNKNOWN","power_profile":"ECO",
                           "radio":{"profile":"OFF","tx":0,"rx":0,"cad_busy":0,"faults":0},
                           "gnss":{"sats_seen":0,"cno_max_dbhz":0},"dropped":0}
                        body=json.dumps(r).encode()
                        ts=str(int(time.time()))
                        sig="sha256="+hmac.new(key,canonical("phosphor-adv",ts,body),hashlib.sha256).hexdigest()
                        headers={"Content-Type":"application/json","X-NH-Device":"phosphor-adv","X-NH-Ts":ts,"X-NH-Sig":sig}
                        url=f"http://127.0.0.1:{gw.server_port}/v1/health"
                        req=urllib.request.Request(url,data=body,headers=headers,method="POST")
                        with urllib.request.urlopen(req,timeout=5) as resp:self.assertEqual(resp.status,204)
                        gw.last_health=float("-inf")
                        with urllib.request.urlopen(req,timeout=5) as resp:self.assertEqual(resp.status,200)
                        gw.last_health=float("-inf")
                        req=urllib.request.Request(url,data=body,headers={**headers,"X-NH-Sig":"sha256="+"0"*64},method="POST")
                        with self.assertRaises(urllib.error.HTTPError) as e:urllib.request.urlopen(req,timeout=5)
                        self.assertEqual(e.exception.code,401)
                    finally:
                        for s in (cs,gw):s.shutdown()
                        for t in threads:t.join()
