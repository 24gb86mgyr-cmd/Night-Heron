import hashlib
import hmac
import json
import sys
import tempfile
import unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from nh_nexus.ingest_health import HealthStore,canonical
from nh_nexus.health_view import health_view
from nh_nexus.convergence import State

class TestView(unittest.TestCase):
    def test_persisted_health_age_projection_and_invalid_row(self):
        with tempfile.TemporaryDirectory() as tmp:
            path=Path(tmp)/"health.sqlite"
            now=1800000000
            key=b"k"*32
            device="test"
            r={"schema":"NH-HEALTH-1","device":device,"boot_id":"a"*32,"seq":1,
               "fw":"NH-CORE-03-HP1","uptime_s":42,"reset_reason":"POWERON","heap_min_free":42000,
               "battery":{"available":False},"charge":"UNKNOWN","power_profile":"ECO",
               "radio":{"profile":"OFF","tx":None,"rx":None,"cad_busy":None,"faults":0},
               "gnss":{"sats_seen":None,"cno_max_dbhz":None},"dropped":0,
               "metrics":{"heap_free":45000,"cpu_mhz":80,"cpu0_pct":None,"cpu1_pct":5}}
            body=json.dumps(r).encode()
            sig="sha256="+hmac.new(key,canonical(device,str(now),body),hashlib.sha256).hexdigest()
            store=HealthStore(path,clock=lambda:now)
            try:
                self.assertEqual(store.accept(device,str(now),sig,body,{device:key},synchronized=True),204)
                view=health_view(path,[device,"other"],now)
                self.assertEqual(view[device]["state"],"fresh")
                self.assertEqual(view[device]["data"]["metrics"]["cpu0_pct"],None)
                self.assertEqual(view["other"]["state"],"unobserved")
                self.assertEqual(health_view(path,[device],now+901)[device]["state"],"stale")
                self.assertEqual(health_view(path,[device],now-6)[device]["state"],"clock_uncertain")
                state=State();state.beat("snapshot","running",30)
                state.set_view({"nodes":{},"device_health":view})
                self.assertIn("device_health",state.snapshot())
                self.assertNotIn("device_health",state.snapshot(include_device_health=False))
                # Historical invalid content cannot leak through the new view.
                r["secret"]="test-only"
                store.db.execute("UPDATE device_health SET record=?",(json.dumps(r),))
                invalid=health_view(path,[device],now)[device]
                self.assertEqual(invalid["state"],"invalid")
                self.assertNotIn("data",invalid)
            finally:store.close()
    def test_absent_database_does_not_create_it(self):
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp)/"missing.sqlite"
            self.assertEqual(health_view(p,["test"])["test"]["state"],"unavailable")
            self.assertFalse(p.exists())
