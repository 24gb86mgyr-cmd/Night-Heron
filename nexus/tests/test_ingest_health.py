import hashlib
import hmac
import json
import tempfile
import unittest
from pathlib import Path
import sys
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from nh_nexus.ingest_health import HealthStore,Reject,canonical

class TestHealth(unittest.TestCase):
    def setUp(self):
        self.tmp=tempfile.TemporaryDirectory()
        self.path=Path(self.tmp.name)/"health.sqlite"
        self.now=1800000000
        self.key=b"k"*32
        self.keys={"phosphor-adv":self.key}
        self.store=HealthStore(self.path,clock=lambda:self.now,max_boots=2,max_rows=3)
        self.r={"schema":"NH-HEALTH-1","device":"phosphor-adv","boot_id":"a"*32,"seq":1,
                "fw":"R03.9.0","uptime_s":42,"reset_reason":"POWERON","heap_min_free":42000,
                "battery":{"available":False},"charge":"UNKNOWN","power_profile":"ECO",
                "radio":{"profile":"OFF","tx":0,"rx":0,"cad_busy":0,"faults":0},
                "gnss":{"sats_seen":0,"cno_max_dbhz":0},"dropped":0}
    def tearDown(self):
        self.store.close()
        self.tmp.cleanup()
    def post(self,body=None,offset=0,route="/v1/health",sync=True,device="phosphor-adv",bad=False):
        body=json.dumps(self.r).encode() if body is None else body
        ts=str(self.now+offset)
        sig="sha256="+hmac.new(self.key,canonical(device,ts,body,path=route),hashlib.sha256).hexdigest()
        return self.store.accept(device,ts,"sha256="+"0"*64 if bad else sig,body,self.keys,synchronized=sync)
    def reject(self,status,**kw):
        with self.assertRaises(Reject) as e:self.post(**kw)
        self.assertEqual(e.exception.status,status)
    def test_auth(self):
        self.reject(401,bad=True)
        self.reject(401,route="/different")
        self.reject(401,offset=301)
        self.reject(403,device="unknown")
        self.reject(503,sync=False)
        self.reject(413,body=b"x"*2049)
        self.assertEqual(self.store.db.execute("SELECT COUNT(*) FROM device_health").fetchone()[0],0)
    def test_schema(self):
        body=json.dumps(self.r).encode()
        self.reject(400,body=body[:-1]+b',"seq":2}')
        self.reject(400,body=body.replace(b'42000',b'NaN'))
        self.r["battery"]["latitude"]=42
        self.reject(400)
        del self.r["battery"]["latitude"]
        self.r["seq"]=True
        self.reject(400)
        self.r["seq"]=1
        self.r["power_profile"]="CHARGE_ONLY"
        self.reject(400)
    def test_replay_and_retention(self):
        self.assertEqual(self.post(),204)
        self.assertEqual(self.post(),200)
        self.r["dropped"]=1
        self.reject(409)
        self.r["seq"]=2
        self.assertEqual(self.post(),204)
        self.now+=31*86400
        self.assertEqual(self.store.prune(),2)
        self.store.close()
        self.store=HealthStore(self.path,clock=lambda:self.now)
        self.assertEqual(self.post(),200)
        self.r["seq"]=1
        self.reject(409)
        self.r["seq"]=3
        self.assertEqual(self.post(),204)
    def test_capacity(self):
        self.assertEqual(self.post(),204)
        self.r["boot_id"]="b"*32
        self.assertEqual(self.post(),204)
        self.r["boot_id"]="c"*32
        self.reject(503)
        self.r["boot_id"]="b"*32
        self.r["seq"]=2
        self.assertEqual(self.post(),204)
        self.r["seq"]=3
        self.reject(503)

    def test_paused_admission_keeps_replay_watermark(self):
        body=json.dumps(self.r).encode()
        ts=str(self.now)
        sig="sha256="+hmac.new(self.key,canonical("phosphor-adv",ts,body),hashlib.sha256).hexdigest()
        args=("phosphor-adv",ts,sig,body,self.keys)
        with self.assertRaises(Reject) as e:
            self.store.accept(*args,synchronized=True,allow_new=False)
        self.assertEqual(e.exception.status,503)
        self.assertEqual(self.store.accept(*args,synchronized=True),204)
        self.assertEqual(self.store.accept(*args,synchronized=True,allow_new=False),200)

    def test_optional_measured_metrics_and_nulls(self):
        self.r["radio"]["cad_busy"]=None
        self.r["gnss"]={"sats_seen":None,"cno_max_dbhz":None}
        self.r["metrics"]={"heap_free":45000,"cpu_mhz":80,"cpu0_pct":None,"cpu1_pct":5}
        self.assertEqual(self.post(),204)
        self.r["seq"]=2
        self.r["metrics"]["cpu0_pct"]=101
        self.reject(400)
        self.r["metrics"]["cpu0_pct"]=None
        self.r["metrics"]["secret"]="test-only"
        self.reject(400)
