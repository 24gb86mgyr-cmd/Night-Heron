"""Protocol fixtures; CI never contacts the real bridge."""
import http.client
import socket
import threading
import unittest
from lab_server import HealthCache, make_server, probe


class HealthTests(unittest.TestCase):
    def run_frame(self, reply):
        client, peer = socket.socketpair()
        def worker():
            with peer:
                request = b""
                while not request.endswith(b"\n"):
                    part = peer.recv(128)
                    if not part:
                        return
                    request += part
                ident = request.split()[1]
                self.assertEqual(request.split()[2], b"PING")
                frame = reply(ident)
                for i in range(0, len(frame), 7):
                    peer.sendall(frame[i:i+7])
        thread = threading.Thread(target=worker, daemon=True)
        thread.start()
        result = probe(lambda address, timeout: client)
        thread.join(1)
        return result

    def test_matching_pong(self):
        result = self.run_frame(lambda i: b"@C5 BEGIN "+i+b"\r\nPONG FROM ESP32-C5\r\n@C5 END "+i+b"\r\n")
        self.assertEqual(result["state"], "ONLINE")
        self.assertIn("rtt_ms", result)

    def test_wrong_id(self):
        result = self.run_frame(lambda i: b"@C5 BEGIN 00000000\nPONG\n@C5 END 00000000\n" if i != b"00000000" else b"@C5 BEGIN 11111111\nPONG\n@C5 END 11111111\n")
        self.assertEqual(result["state"], "UNVERIFIED")

    def test_missing_pong(self):
        self.assertEqual(self.run_frame(lambda i: b"@C5 BEGIN "+i+b"\nNOT PONG\n@C5 END "+i+b"\n")["state"], "UNVERIFIED")

    def test_incomplete(self):
        self.assertEqual(self.run_frame(lambda i: b"@C5 BEGIN "+i+b"\nPONG\n")["state"], "UNVERIFIED")

    def test_failure(self):
        def refused(*args, **kwargs):
            raise ConnectionRefusedError()
        self.assertEqual(probe(refused)["state"], "UNREACHABLE")

    def test_cache_and_loopback(self):
        calls = []
        def check():
            calls.append(1)
            return {"state":"ONLINE","detail":"fixture","rtt_ms":12}
        cache = HealthCache(check)
        cache.get()
        cache.get()
        self.assertEqual(len(calls), 1)
        server = make_server(0, check)
        thread = threading.Thread(target=server.serve_forever, daemon=True)
        thread.start()
        try:
            conn = http.client.HTTPConnection("127.0.0.1",server.server_port,timeout=2)
            conn.request("GET","/api/c5/health")
            r=conn.getresponse()
            self.assertEqual(r.status,200)
            self.assertIn(b'"ONLINE"',r.read())
            conn.request("GET","/api/c5/health",headers={"Host":"untrusted.invalid"})
            r=conn.getresponse()
            self.assertEqual(r.status,403)
            r.read()
            conn.close()
            self.assertEqual(len(calls),2)
        finally:
            server.shutdown()
            server.server_close()
            thread.join(2)


if __name__ == "__main__":
    unittest.main()
