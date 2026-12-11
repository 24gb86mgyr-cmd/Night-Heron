"""Local-only Lab server with independent fixed C5 health probe."""
import argparse
import json
import secrets
import socket
import threading
import time
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

HOST, PORT = "10.0.0.92", 2323
ROOT = Path(__file__).resolve().parent
PATH = "/api/c5/health"


def probe(connector=socket.create_connection):
    started = time.monotonic()
    deadline = started + 3
    token = secrets.token_hex(4).encode("ascii")
    begin, end = b"@C5 BEGIN " + token, b"@C5 END " + token
    seen = pong = False
    total = 0
    line = bytearray()
    try:
        with connector((HOST, PORT), timeout=2) as conn:
            conn.settimeout(max(0.001, deadline - time.monotonic()))
            conn.sendall(b"@C5 " + token + b" PING\n")
            while True:
                remaining = deadline - time.monotonic()
                if remaining <= 0:
                    raise TimeoutError()
                conn.settimeout(remaining)
                data = conn.recv(512)
                if not data:
                    return {"state":"UNVERIFIED","detail":"Incomplete frame"}
                for char in data:
                    total += 1
                    if total > 65536 or char == 0:
                        return {"state":"UNVERIFIED","detail":"Invalid frame"}
                    if char != 10:
                        if len(line) >= 512:
                            return {"state":"UNVERIFIED","detail":"Oversized line"}
                        line.append(char)
                        continue
                    row = bytes(line).rstrip(b"\r")
                    line.clear()
                    if not seen:
                        seen = row == begin
                    elif row == end:
                        if pong:
                            return {"state":"ONLINE","detail":"Matching framed PONG","rtt_ms":round((time.monotonic()-started)*1000)}
                        return {"state":"UNVERIFIED","detail":"Missing PONG"}
                    elif row.startswith(b"@C5 "):
                        return {"state":"UNVERIFIED","detail":"Unexpected frame marker"}
                    elif row in (b"PONG", b"PONG FROM ESP32-C5"):
                        pong = True
    except OSError:
        return {"state":"UNREACHABLE","detail":"TCP probe failed or timed out"}


class HealthCache:
    def __init__(self, check=probe):
        self.check = check
        self.lock = threading.Lock()
        self.at = None
        self.value = None

    def get(self):
        with self.lock:
            if self.at is None or time.monotonic()-self.at >= 20:
                self.value = self.check()
                self.at = time.monotonic()
            return dict(self.value, age_ms=round((time.monotonic()-self.at)*1000), endpoint=f"{HOST}:{PORT}")


class Handler(SimpleHTTPRequestHandler):
    def __init__(self, *args, **kwargs):
        super().__init__(*args, directory=str(ROOT), **kwargs)

    def do_GET(self):
        if self.path not in (PATH, "/api/mqtt/status"):
            return super().do_GET()
        authority = f"127.0.0.1:{self.server.server_port}"
        if (self.headers.get("Host") != authority
                or self.headers.get("Sec-Fetch-Site") == "cross-site"
                or self.headers.get("Origin") not in (None, "http://" + authority)):
            self.send_error(403)
            return
        if self.path == "/api/mqtt/status":
            fabric = getattr(self.server, "fabric", None)
            value = fabric.status() if fabric else {"schema":1,"broker":"NOT STARTED","delivery":"WAITING","observation":None,"history":[]}
        else:
            value = self.server.health.get()
        body = json.dumps(value).encode("utf-8")
        self.send_response(200)
        self.send_header("Content-Type", "application/json")
        self.send_header("Cache-Control", "no-store")
        self.send_header("X-Content-Type-Options", "nosniff")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)


def make_server(port=8765, check=probe):
    server = ThreadingHTTPServer(("127.0.0.1", port), Handler)
    server.health = HealthCache(check)
    return server


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--port", type=int, default=8765)
    args = parser.parse_args()
    with make_server(args.port) as server:
        print(f"Night Heron Lab: http://127.0.0.1:{server.server_port}/", flush=True)
        server.serve_forever()
