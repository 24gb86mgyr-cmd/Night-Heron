import importlib.util
import json
from pathlib import Path
import threading
import unittest
import urllib.request
from unittest.mock import patch

spec = importlib.util.spec_from_file_location("neon_viewer", Path(__file__).resolve().parents[1]/"tools/neon.py")
neon = importlib.util.module_from_spec(spec)
spec.loader.exec_module(neon)

BASE = dict(state="ONLINE", probes=3, passed=3, window=3, window_passed=3, rtt_ms=82)


class NeonTests(unittest.TestCase):
    def test_legacy(self):
        self.assertEqual(neon.decode(json.dumps(BASE)), BASE)

    def test_stale(self):
        for state in ("STALE", "UNREACHABLE", "DEGRADED"):
            d = neon.decode(json.dumps(dict(BASE, state=state, radio={"channel": 44})))
            self.assertIsNone(d["radio"])
            self.assertIsNone(d["rtt_ms"])

    def test_bounds(self):
        for obj in (None, {}, dict(BASE, passed=4), dict(BASE, history=[{}]*121)):
            with self.assertRaises(ValueError):
                neon.decode(json.dumps(obj))

    def test_expired_feed(self):
        f = neon.Feed()
        f.last = (100, BASE)
        with patch.object(neon.time, "monotonic", return_value=110):
            self.assertNotIn("state", f.read())

    def test_local_only(self):
        f = neon.Feed()
        f.last = (neon.time.monotonic(), BASE)
        with neon.server(f) as httpd:
            t = threading.Thread(target=httpd.serve_forever, daemon=True)
            t.start()
            try:
                url = "http://127.0.0.1:%d" % httpd.server_port
                endpoint = url + httpd.route + "snapshot"
                with urllib.request.urlopen(endpoint, timeout=2) as response:
                    self.assertEqual(json.load(response), BASE)
                    self.assertEqual(response.headers["Cache-Control"], "no-store")
                for req, code in [(url + "/", 404), (urllib.request.Request(endpoint, headers={"Host":"other"}), 403),
                                  (urllib.request.Request(endpoint, method="POST"), 501)]:
                    with self.assertRaises(urllib.error.HTTPError) as cm:
                        urllib.request.urlopen(req, timeout=2)
                    self.assertEqual(cm.exception.code, code)
            finally:
                httpd.shutdown()
                t.join(2)

    def test_session(self):
        import io
        import subprocess
        proc = subprocess.CompletedProcess([], 0)
        proc.stdin = io.BytesIO()
        proc.stdout = io.BytesIO(json.dumps(BASE).encode() + b"\nnull\n")
        f = neon.Feed()
        seen = []
        with patch.object(neon.time, "sleep", side_effect=lambda _: seen.append(f.read())):
            f.follow(proc)
        self.assertEqual(seen[0], BASE)
        self.assertIn("notice", seen[1])
        self.assertIn("disconnected", f.read()["notice"])
        self.assertEqual(proc.stdin.getvalue(), b"snapshot\n" * 3)
