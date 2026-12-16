"""Option A: gateway forwards original signed bytes to loopback core.
The gateway never possesses the device key; the core revalidates everything.
No arbitrary proxy destination and no LAN route is enabled by default.
"""
from __future__ import annotations
import grp
import http.client
import os
import re
import stat
import threading
import time
from pathlib import Path
from .ingest_health import HealthStore, Reject, DEVICE, MAX_BODY, verify, parse
from .doctor import synchronized

HEADERS=("X-NH-Device","X-NH-Ts","X-NH-Sig")

def signed_request(handler):
    if handler.headers.get_all("Transfer-Encoding"):
        raise Reject(411,"length required")
    lengths=handler.headers.get_all("Content-Length",[])
    if len(lengths)!=1 or not re.fullmatch(r"[0-9]{1,8}",lengths[0]):
        raise Reject(411,"length required")
    n=int(lengths[0])
    if n>MAX_BODY:raise Reject(413,"body size")
    if n==0:raise Reject(400,"empty body")
    types=handler.headers.get_all("Content-Type",[])
    if types!=["application/json"]:raise Reject(400,"content type")
    values={}
    for key in HEADERS:
        a=handler.headers.get_all(key,[])
        if len(a)!=1 or len(a[0])>128 or not a[0].isascii() or any(ord(c)<32 or ord(c)>126 for c in a[0]):
            raise Reject(400,"header")
        values[key]=a[0]
    try:body=handler.rfile.read(n)
    except OSError:raise Reject(400,"body incomplete") from None
    if len(body)!=n:raise Reject(400,"body incomplete")
    return values,body

def reply(handler,status):
    body=b'{"duplicate":true}\n' if status==200 else b""
    handler.close_connection=True
    handler.send_response(status)
    handler.send_header("Content-Type","application/json")
    handler.send_header("Content-Length",str(len(body)))
    handler.send_header("Cache-Control","no-store")
    handler.send_header("Connection","close")
    if status in (429,503):handler.send_header("Retry-After","3")
    handler.end_headers()
    if body:handler.wfile.write(body)

def load_keys(mapping):
    if not isinstance(mapping,dict) or not 1<=len(mapping)<=32:raise ValueError("health key enrollment")
    gid=grp.getgrnam("nightheron").gr_gid
    out={}
    for device,path in mapping.items():
        if not DEVICE.fullmatch(device):raise ValueError("invalid device label")
        fd=os.open(path,os.O_RDONLY|os.O_NOFOLLOW|os.O_NONBLOCK)
        try:
            s=os.fstat(fd)
            if not stat.S_ISREG(s.st_mode) or stat.S_IMODE(s.st_mode)!=0o640 or s.st_uid!=0 or s.st_gid!=gid:
                raise ValueError("unsafe health key file")
            raw=os.read(fd,129).strip()
            if not re.fullmatch(b"[0-9a-fA-F]{64}",raw):raise ValueError("health key format")
            out[device]=bytes.fromhex(raw.decode("ascii"))
        finally:os.close(fd)
    if len(set(out.values()))!=len(out):raise ValueError("duplicate device key")
    return out

class CoreHealth:
    def __init__(self,path,keys,*,clock_sync=synchronized,admit=lambda:True):
        self.path,self.keys,self.clock_sync=Path(path),keys,clock_sync
        self.lock=threading.Lock()
        self.admit=admit
        st=HealthStore(self.path);st.close()
    def accept(self,headers,body):
        if not self.lock.acquire(blocking=False):raise Reject(429,"busy")
        try:
            store=HealthStore(self.path)
            try:
                # Time synchronization must be independently established.
                sync=self.clock_sync()
                # Authenticate and validate before any retention write.
                verify(headers["X-NH-Device"],headers["X-NH-Ts"],headers["X-NH-Sig"],body,self.keys,time.time(),synchronized=sync)
                parse(body,headers["X-NH-Device"])
                allowed=self.admit()
                if allowed:
                    store.prune(limit=500)
                return store.accept(headers["X-NH-Device"],headers["X-NH-Ts"],headers["X-NH-Sig"],body,self.keys,synchronized=sync,allow_new=allowed)
            finally:store.close()
        finally:self.lock.release()

def forward(headers,body,port=8787):
    if type(port) is not int or not 1<=port<=65535:raise Reject(503,"handoff config")
    c=http.client.HTTPConnection("127.0.0.1",port,timeout=5)
    try:
        c.request("POST","/internal/health",body=body,headers={**headers,"Content-Type":"application/json"})
        r=c.getresponse()
        if r.status not in (200,204,400,401,403,409,411,413,429,503):
            raise Reject(503,"handoff unavailable")
        return r.status
    except (OSError,http.client.HTTPException):
        raise Reject(503,"handoff unavailable") from None
    finally:c.close()
