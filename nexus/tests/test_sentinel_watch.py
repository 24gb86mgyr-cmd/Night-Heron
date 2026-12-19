"""Localhost v7 fixture. No radios, credentials or external services required."""
import importlib.util
import socket
import tempfile
import threading
import unittest
from pathlib import Path
from unittest.mock import patch

spec = importlib.util.spec_from_file_location(
    "sentinel_watch", Path(__file__).resolve().parents[1] / "tools/sentinel_watch.py")
watch = importlib.util.module_from_spec(spec)
spec.loader.exec_module(watch)


class TestHeartbeat(unittest.TestCase):
    def exchange(self, reply, timeout=2):
        requests = []
        with socket.create_server(("127.0.0.1", 0)) as listener:
            listener.settimeout(3)

            def peer():
                with listener.accept()[0] as conn:
                    conn.settimeout(2)
                    with conn.makefile("rb") as wire:
                        req = wire.readline(128)
                    requests.append(req)
                    try:
                        for part in reply(req.split()[1]):
                            conn.sendall(part)
                    except OSError:
                        pass

            thread = threading.Thread(target=peer, daemon=True)
            thread.start()
            try:
                return watch.ping(*listener.getsockname(), timeout=timeout)
            finally:
                thread.join(3)
                self.assertFalse(thread.is_alive())
                self.assertRegex(requests[0], rb"^@C5 [0-9a-f]{8} PING\n$")

    def test_menu_and_crlf(self):
        def reply(rid):
            yield b"ESP32-C5 READY [v7.1.1-ble-health-core4-candidate]\r\n"
            yield b"MENU\r\n" * 300
            yield b"@C5 BE"
            yield b"GIN " + rid + b"\r\nPONG FROM ESP32-C5\r\n\r\n@C5 END " + rid + b"\r\n"
        self.assertGreaterEqual(self.exchange(reply), 0)

    def test_wrong_id_and_untrusted_payloads(self):
        for body in (b"wrong", b"PONG FROM ESP32-C5 extra", b"@C5 BEGIN deadbeef",
                     b"PONG FROM ESP32-C5\n@C5 END wrong"):
            with self.subTest(body=body), self.assertRaises(ValueError):
                self.exchange(lambda rid: [b"@C5 BEGIN " + rid + b"\n" + body +
                                           b"\n@C5 END " + rid + b"\n"])

    def test_short_and_oversized(self):
        for frame, error in ((b"PONG FROM ESP32-C5\n", EOFError), (b"", EOFError),
                             (b"x"*1025, ValueError), (b"x\n"*17000, ValueError)):
            with self.subTest(size=len(frame)), self.assertRaises(error):
                self.exchange(lambda rid: [frame])

    def test_stalled_peer(self):
        release = threading.Event()
        def stalled(rid):
            release.wait(0.4)
            yield b""
        with self.assertRaises(TimeoutError):
            self.exchange(stalled, timeout=0.1)

    def test_outage_and_recovery(self):
        w = watch.Watch()
        for i, pause in enumerate([30, 30, 60, 120, 120]):
            d = w.record(None, "timeout", "now")
            self.assertEqual(d["next_seconds"], pause)
            self.assertEqual(d["state"], "DEGRADED" if i < 2 else "UNREACHABLE")
        self.assertIsNone(d["median_ms"])
        d = w.record(42, None, "later")
        self.assertEqual((d["recoveries"], d["state"], d["next_seconds"]), (1, "ONLINE", 30))
        self.assertEqual(d["passed"], 1)

    def test_ring_and_percentile(self):
        w = watch.Watch()
        for _ in range(30):
            w.record(None, "early close", "t")
            w.record(5, None, "t")
        for i in range(1, 121):
            d = w.record(i, None, "t")
        self.assertEqual((d["median_ms"], d["p95_ms"], d["window"]), (60.5, 114, 120))
        self.assertEqual(len(d["events"]), 12)

    def test_stale_and_atomic_snapshot(self):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "status.json"
            data = watch.Watch().record(10, None, "now")
            watch.publish(data, path)
            self.assertEqual(watch.snapshot(path)["state"], "ONLINE")
            with patch.object(watch.time, "monotonic", return_value=data["expires"]):
                self.assertEqual(watch.snapshot(path)["state"], "STALE")
            self.assertEqual(list(path.parent.iterdir()), [path])

    def test_sanitized_failure(self):
        with patch.object(watch, "ping", side_effect=OSError("sensitive")):
            self.assertEqual(watch.sample("unused"), (None, "transport error"))
