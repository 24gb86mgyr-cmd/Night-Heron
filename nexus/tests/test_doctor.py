import contextlib
import io
import json
import tempfile
import unittest
import sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from nh_nexus.service import main

class TestDoctor(unittest.TestCase):
    def test_read_only_and_secret_safe(self):
        with tempfile.TemporaryDirectory() as d:
            p=Path(d)
            secret=p/"password"
            secret.write_text("DO_NOT_PRINT_CANARY")
            cfg=p/"nexus.toml"
            cfg.write_text(f'[nexus]\nstate_dir="{p / "missing"}"\n[health]\nbind="127.0.0.1"\n[mqtt]\nenabled=true\nusername="nexus"\npassword_file="{secret}"\n')
            out=io.StringIO()
            with contextlib.redirect_stdout(out):
                rc=main(["doctor","--config",str(cfg),"--json"])
            self.assertIn(rc,(1,2))
            result=json.loads(out.getvalue())
            self.assertEqual(len(result["checks"]),12)
            self.assertNotIn("DO_NOT_PRINT_CANARY",out.getvalue())
            self.assertFalse((p/"missing").exists())
            self.assertEqual(secret.read_text(),"DO_NOT_PRINT_CANARY")
    def test_bad_config(self):
        with tempfile.TemporaryDirectory() as d:
            p=Path(d)/"config"
            p.write_text("bad = [")
            out=io.StringIO()
            with contextlib.redirect_stdout(out):
                self.assertEqual(main(["doctor","--config",str(p),"--json"]),2)
            self.assertEqual(json.loads(out.getvalue())["checks"][0]["status"],"FAIL")

    def test_gateway_wildcard_and_cleartext_remote_mqtt_fail(self):
        from nh_nexus.doctor import doctor
        with tempfile.TemporaryDirectory() as d:
            cfg={"nexus":{"state_dir":d},"health":{"bind":"127.0.0.1","port":8787},
                 "fourcast":{"bind":"0.0.0.0","port":8788,"allowed_clients":[]},
                 "mqtt":{"enabled":True,"host":"example.invalid","port":1883,"tls":False}}
            _,checks=doctor(cfg)
            self.assertEqual(next(x for x in checks if x["id"]=="C-07")["status"],"FAIL")
