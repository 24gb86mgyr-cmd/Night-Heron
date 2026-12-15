"""Loopback-only replay of explicitly projected, checksum-verified captures."""
import hashlib
import json
import re
import socketserver
from pathlib import Path

SAFE={
 "VERSION":re.compile(rb"ESP32-C5 BRIDGE VERSION: v[0-9.]+(?:-[a-zA-Z0-9-]+)?\n"),
 "PING":re.compile(rb"PONG FROM ESP32-C5\n"),
}

def load(root):
    root=Path(root)
    manifest=json.loads((root/"manifest.json").read_text())
    if manifest.get("schema")!="NH-C5-FIXTURE-1":raise ValueError("fixture schema")
    replies={}
    for command,item in manifest["commands"].items():
        if command not in SAFE or item["file"] not in ("version.fixture","ping.fixture"):
            raise ValueError("fixture command")
        body=(root/item["file"]).read_bytes()
        if hashlib.sha256(body).hexdigest()!=item["sha256"] or not SAFE[command].fullmatch(body):
            raise ValueError("fixture projection or checksum")
        replies[command]=body
    return replies

def server(root):
    replies=load(root)
    class Handler(socketserver.StreamRequestHandler):
        def handle(self):
            self.request.settimeout(2)
            line=self.rfile.readline(128)
            m=re.fullmatch(rb"@C5 ([0-9a-fA-F]{8}) (VERSION|PING)\n",line)
            if not m:return
            rid,cmd=m.groups()
            self.wfile.write(b"@C5 BEGIN "+rid+b"\n"+replies[cmd.decode()]+b"@C5 END "+rid+b"\n")
    return socketserver.TCPServer(("127.0.0.1",0),Handler)
