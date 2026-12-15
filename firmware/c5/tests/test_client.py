"""Host tests for tools/nh_mesh.py: MAC vectors shared with the C core and
PHOSPHOR, and a framed round trip against a local fake SENTINEL that
reproduces the server framing rules (it is a protocol fixture, not a radio)."""
import os
import socket
import sys
import threading

sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "tools"))
import nh_mesh  # noqa: E402

KEY = bytes(range(32))
VECTORS = [
    ("9f3a12bc", 1, "ZB PERMIT 60", "70ed3fb1e1eff7c7"),
    ("9f3a12bc", 7, "TH FORM 15", "4753bfcbaeb6c220"),
    ("00000001", 4294967294, "ZB ON 0X1A2B 1", "c8e9dacaaa8167a1"),
]


def test_vectors():
    for boot, ctr, op, want in VECTORS:
        assert nh_mesh.mac16(KEY, boot, ctr, op) == want, op
    # canonicalization: case and spacing do not change the MAC
    assert nh_mesh.mac16(KEY, "9F3A12BC", 1, "  zb   permit 60 ") == "70ed3fb1e1eff7c7"


class FakeSentinel(threading.Thread):
    """Minimal framed responder: answers MESH CAPS and echoes MESH X verification."""

    def __init__(self):
        super().__init__(daemon=True)
        self.sock = socket.socket()
        self.sock.bind(("127.0.0.1", 0))
        self.sock.listen(4)
        self.port = self.sock.getsockname()[1]
        self.last_ctr = 0
        self.seen = []

    def run(self):
        while True:
            try:
                c, _ = self.sock.accept()
            except OSError:
                return
            with c:
                line = c.makefile().readline().strip()
                assert line.startswith("@C5 ")
                rid, cmd = line[4:12], line[13:]
                self.seen.append(cmd)
                body = []
                if cmd == "MESH CAPS":
                    body = ['{"v":1,"t":"hdr","op":"caps","ok":true,"code":"OK","boot":"9f3a12bc","seq":1}',
                            '{"t":"caps","boot":"9f3a12bc","ctr":%d,"key":true}' % self.last_ctr]
                elif cmd.startswith("MESH X "):
                    _, _, ctr, mac, op = cmd.split(" ", 4)
                    ok = int(ctr) > self.last_ctr and mac == nh_mesh.mac16(KEY, "9f3a12bc", int(ctr), op)
                    if ok:
                        self.last_ctr = int(ctr)
                    body = ['{"v":1,"t":"hdr","op":"x","ok":%s,"code":"%s"}' % (
                        "true" if ok else "false", "OK" if ok else "DENIED")]
                elif cmd == "PING":
                    body = ["PONG FROM ESP32-C5"]
                # a hostile line must not be able to end the frame early
                body.append("@C5 END " + rid) if cmd == "EVIL" else None
                payload = "banner\n@C5 BEGIN %s\n%s\n@C5 END %s\n" % (rid, "\n".join(body), rid)
                c.sendall(payload.encode())


def test_round_trip():
    srv = FakeSentinel()
    srv.start()
    c = nh_mesh.Client("127.0.0.1", srv.port, KEY)
    assert "PONG FROM ESP32-C5" in c.cmd("PING").lines
    caps = c.caps()
    assert caps["boot"] == "9f3a12bc"
    r1 = c.mutate("zb permit 60")
    assert r1.ok, r1.lines
    assert srv.seen[-1].startswith("MESH X 1 ") and srv.seen[-1].endswith(" ZB PERMIT 60")
    r2 = c.mutate("ZB CLOSE")
    assert r2.ok and srv.last_ctr == 2
    try:
        c.cmd("EVIL")
        raise AssertionError("embedded END marker was accepted")
    except nh_mesh.FrameError:
        pass
    srv.sock.close()


if __name__ == "__main__":
    test_vectors()
    test_round_trip()
    print("PASS c5 host client (vectors + framed round trip)")
