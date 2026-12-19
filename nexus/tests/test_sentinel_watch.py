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
    def exchange(self, reply, timeout=2, command=b"PING"):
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
                return watch.exchange(listener.getsockname()[0], command, listener.getsockname()[1], timeout)
            finally:
                thread.join(3)
                self.assertFalse(thread.is_alive())
                self.assertRegex(requests[0], rb"^@C5 [0-9a-f]{8} " + command + rb"\n$")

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

    def test_status(self):
        body = (b"Wi-Fi: CONNECTED\nSSID: private\nRSSI: -52\nChannel: 44\n"
                b"Band: 5 GHz\nTCP: 2323\n")
        def check(payload):
            return self.exchange(lambda rid: [b"menu\n@C5 BEGIN " + rid + b"\n",
                                              payload, b"@C5 END " + rid + b"\n"], command=b"STATUS")
        self.assertEqual(check(body), dict(band="5 GHz", channel=44, rssi_dbm=-52,
                                           nexus_reported="NOT_REPORTED"))
        for state in ("WAITING", "STALE", "AUTHENTICATED", "UNCONFIGURED"):
            self.assertEqual(check(body + b"NEXUS: " + state.encode() + b"\n")["nexus_reported"], state)
        for bad in (body + b"RSSI: -67\n", body + b"NEXUS: invalid\n",
                    body.replace(b"-52", b"12"), body.replace(b"TCP", b"X"),
                    body + b"@C5 END wrong\n"):
            with self.assertRaises(ValueError):
                check(bad)

    def test_schedule_and_freshness(self):
        supervisor = watch.Supervisor()
        def tick(dt):
            clock.return_value += dt
        report = dict(nexus_reported="AUTHENTICATED")
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "status.json"
            publish = watch.publish
            with patch.object(watch, "publish", lambda d: publish(d, path)), \
                 patch.object(watch.time, "monotonic", return_value=0) as clock, \
                 patch.object(watch.time, "sleep") as sleep, \
                 patch.object(watch, "ping", return_value=31) as ping, \
                 patch.object(watch, "radio", return_value=report) as radio:
                sleep.side_effect = tick
                supervisor.cycle("unused")
                self.assertEqual([x.args[0] for x in sleep.call_args_list], [15, 15])
                self.assertEqual(watch.snapshot(path)["radio"], report)
                clock.return_value = 60
                self.assertIsNone(watch.snapshot(path)["radio"])
                ping.side_effect = TimeoutError
                supervisor.cycle("unused")
                self.assertEqual(radio.call_count, 1)
                self.assertEqual(watch.snapshot(path)["state"], "DEGRADED")
                ping.side_effect = None
                radio.side_effect = EOFError
                supervisor.cycle("unused")
                d = watch.snapshot(path)
                self.assertEqual((d["passed"], d["radio_error"], d["radio"]), (2, "early close", None))
                for _ in range(125):
                    supervisor.cycle("unused")
                self.assertEqual(len(watch.snapshot(path)["history"]), 120)
