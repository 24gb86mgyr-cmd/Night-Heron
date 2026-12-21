"""4CAST end to end: the ADV's own client against the real gateway, NWS simulated.

Builds firmware/R03.0/tests/e2e/fourcast_client.cpp (src/FourCastClient.h and FourCast2.h
for the host) and runs it against make_server + AsyncWeather + Weather from
nh_nexus.fourcast on loopback. Only the upstream NWS fetch is faked, so the HTTP framing,
pending/retry handshake, 4C2 record, stale ageing and error status codes are the real ones.
Skipped when no C++ compiler is available. NH_SLOW=1 adds the ~40 s "NWS down, no cache" run.
"""
import os
import shutil
import subprocess
import sys
import tempfile
import threading
import time
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from nh_nexus.fourcast import AsyncWeather, Weather, build_record, make_server
from test_fourcast import POINT, FC, HR, AL

ROOT = Path(__file__).resolve().parents[2]
DRIVER = ROOT / "firmware/R03.0/tests/e2e/fourcast_client.cpp"
FAKES = ROOT / "firmware/R03.0/tests/fakes"
CXX = os.environ.get("CXX") or shutil.which("c++") or shutil.which("g++") or shutil.which("clang++")
HOST = "10.0.0.67"  # the configured NEXUS address the client validates and targets


class Clock:
    """Shared, adjustable clock for Weather and AsyncWeather."""
    def __init__(self):
        self.t = 1_000_000.0
    def __call__(self):
        return self.t


@unittest.skipUnless(CXX and DRIVER.exists(), "C++ compiler or ADV driver source not available")
class TestFourcastAdvEndToEnd(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.exe = Path(cls.tmp.name) / "fourcast_client"
        subprocess.run([CXX, "-std=c++17", "-Wall", "-Wextra", "-I", str(FAKES), str(DRIVER), "-o", str(cls.exe)],
                       check=True, capture_output=True, text=True)

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def setUp(self):
        self.calls = []
        self.upstream_ok = True
        self.clock = Clock()
        def fetch(url):
            self.calls.append(url)
            if not self.upstream_ok:
                raise OSError("NWS offline (simulated)")
            if "/points/" in url:
                return POINT
            if "/alerts/" in url:
                return AL
            return HR if url.endswith("/hourly") else FC
        self.weather = AsyncWeather(Weather({"02129": (42.36, -71.06)}, fetch, clock=self.clock), clock=self.clock)
        self.server = None

    def tearDown(self):
        self.stop()

    def start(self, weather=None):
        self.server = make_server("127.0.0.1", 0, [], weather or self.weather)
        self.thread = threading.Thread(target=self.server.serve_forever, daemon=True)
        self.thread.start()
        return self.server.server_port

    def stop(self):
        if self.server:
            self.server.shutdown()
            self.thread.join()
            self.server.server_close()
            self.server = None

    def device(self, port, zip_code="02129", units="C", timeout_ms=60000):
        out = subprocess.run([str(self.exe), HOST, str(port), zip_code, units, str(timeout_ms)],
                             check=True, capture_output=True, text=True, timeout=timeout_ms / 1000 + 10).stdout
        return dict(line.split("=", 1) for line in out.splitlines())

    def test_cold_cache_pending_then_fresh_forecast(self):
        port = self.start()
        r = self.device(port)
        self.assertEqual(r["status"], "FORECAST READY")
        self.assertEqual(r["failed"], "0")
        self.assertEqual(r["target"], f"{HOST}:8788")
        # First request finds an empty cache (503 pending), the client waits 3 s and retries.
        self.assertGreaterEqual(int(r["attempts"]), 2)
        self.assertEqual((r["valid"], r["location"], r["units"]), ("1", "02129", "C"))
        self.assertEqual(r["temp"], "3")  # first hourly period, 38 F, in the requested unit
        self.assertEqual((r["stale"], r["old"]), ("0", "0"))
        self.assertEqual(r["place"], "South_Boston,MA")
        self.assertGreaterEqual(int(r["nh"]), 1)
        self.assertGreaterEqual(int(r["nd"]), 1)
        self.assertEqual((r["has_alerts"], r["alerts"]), ("1", "0"))
        self.assertEqual(len(self.calls), 4)  # point, forecast, hourly, alerts

    def test_warm_cache_answers_on_first_attempt(self):
        port = self.start()
        self.device(port)
        time.sleep(1.1)  # gateway admits one request per second
        r = self.device(port, units="C")
        self.assertEqual((r["status"], r["attempts"]), ("FORECAST READY", "1"))
        self.assertEqual(len(self.calls), 4)  # served from cache, no new upstream fetch

    def test_stale_forecast_when_nws_down(self):
        port = self.start()
        self.device(port)
        self.clock.t += 2000  # 33 min later NWS is down; gateway serves its cached record, aged
        self.upstream_ok = False
        time.sleep(1.1)
        r = self.device(port)
        self.assertEqual(r["status"], "FORECAST READY")
        self.assertEqual((r["valid"], r["stale"], r["old"]), ("1", "1", "1"))
        self.assertGreaterEqual(int(r["age"]), 2000)
        self.assertEqual((r["has_alerts"], r["alerts"]), ("0", "-1"))  # alerts older than 15 min: unknown, not zero

    def test_unknown_zip_stops_at_once(self):
        port = self.start()
        r = self.device(port, zip_code="90210")
        self.assertEqual((r["status"], r["failed"], r["attempts"]), ("ZIP UNKNOWN TO NEXUS", "1", "1"))
        self.assertLess(int(r["elapsed_ms"]), 2000)
        self.assertEqual(self.calls, [])  # no upstream request for a ZIP the gateway cannot place

    def test_gateway_down(self):
        port = self.start()
        self.stop()
        r = self.device(port, timeout_ms=10000)
        self.assertEqual((r["status"], r["failed"], r["valid"]), ("NEXUS UNREACHABLE", "1", "0"))

    def test_record_for_other_location_rejected(self):
        class Wrong:
            def query(self, q):
                return build_record("11111", POINT, FC, HR, AL, 0, 0, units=q.get("units", ["F"])[0])
        port = self.start(Wrong())
        r = self.device(port)
        self.assertEqual((r["status"], r["failed"], r["valid"]), ("INVALID FORECAST", "1", "0"))

    @unittest.skipUnless(os.environ.get("NH_SLOW") == "1", "about 40 s; set NH_SLOW=1")
    def test_nws_down_no_cache_gives_up(self):
        self.upstream_ok = False
        port = self.start()
        r = self.device(port, timeout_ms=60000)
        self.assertEqual((r["status"], r["failed"], r["valid"]), ("NWS UNAVAILABLE / NO CACHE", "1", "0"))
        self.assertLessEqual(int(r["attempts"]), 12)


if __name__ == "__main__":
    unittest.main()
