"""Opt-in PHOSPHOR health handoff. Core alone authenticates and persists.
No keys, signed bodies, locations or exception details are logged.
"""
from __future__ import annotations
import http.client
import ipaddress
import os
import re
import sqlite3
import stat
import threading
import time
from pathlib import Path
from .ingest_health import HealthStore, Reject, MAX_BODY, DEVICE
from .doctor import synchronized

ROUTE="/v1/health"
HEADERS=("X-NH-Device","X-NH-Ts","X-NH-Sig")

def request_body(handler):
    if handler.headers.get_all("Transfer-Encoding"):
        raise Reject(400,"unsupported framing")
    vals=handler.headers.get_all("Content-Length") or []
    if len(vals)!=1 or not re.fullmatch(r"[0-9]{1,10}",vals[0]):
        raise Reject(400,"length")
    n=int(vals[0])
    if n>MAX_BODY:
        raise Reject(413,"size")
    if not n:
        raise Reject(400,"empty")
    values=[]
    for name in HEADERS:
        v=handler.headers.get_all(name) or []
        if len(v)!=1 or len(v[0])>128 or not v[0].isascii():
            raise Reject(400,"header")
        values.append(v[0])
    body=handler.rfile.read(n)
    if len(body)!=n:
        raise Reject(400,"truncated")
    return (*values,body)

def reply(handler,status):
    handler.close_connection=True
    handler.send_response(status)
    handler.send_header("Content-Length","0")
    handler.send_header("Cache-Control","no-store")
    handler.end_headers()

def load_keys(files):
    if not isinstance(files,dict) or not 1<=len(files)<=32:
        raise ValueError("health key enrollment required")
    keys={}
    for device,path in files.items():
        if not DEVICE.fullmatch(device):
            raise ValueError("invalid device enrollment")
        # No symlink traversal for the key file itself. Owner/group are checked
        # separately by DOCTOR; local development may use 0600.
        fd=os.open(path,os.O_RDONLY|os.O_NOFOLLOW|os.O_NONBLOCK)
        with os.fdopen(fd,"rb") as f:
            st=os.fstat(f.fileno())
            if not stat.S_ISREG(st.st_mode) or stat.S_IMODE(st.st_mode) not in (0o600,0o640):
                raise ValueError("unsafe health key permissions")
            raw=f.read(66).strip()
        if not re.fullmatch(rb"[0-9a-fA-F]{64}",raw):
            raise ValueError("health key must contain 32 hex bytes")
        keys[device]=bytes.fromhex(raw.decode("ascii"))
    return keys

class CoreHealth:
    def __init__(self,path,keys,*,clock=time.time,clock_ok=synchronized):
        self.path=Path(path)
        self.keys=keys
        self.clock=clock
        self.clock_ok=clock_ok
        self.lock=threading.Lock()
        self.last_prune=float("-inf")

    def __call__(self,device,ts,sig,body):
        if not self.lock.acquire(blocking=False):
            return 503
        try:
            store=HealthStore(self.path,clock=self.clock)
            try:
                # Prune in bounded batches, not on every request.
                now=time.monotonic()
                if now-self.last_prune>=60:
                    store.prune(limit=1000)
                    self.last_prune=now
                return store.accept(device,ts,sig,body,self.keys,synchronized=self.clock_ok())
            finally:
                store.close()
        except Reject as e:
            return e.status
        except (OSError,sqlite3.Error,ValueError):
            return 503
        finally:
            self.lock.release()

class Handoff:
    def __init__(self,host="127.0.0.1",port=8787):
        if not ipaddress.ip_address(host).is_loopback or type(port) is not int or not 1<=port<=65535:
            raise ValueError("health handoff must use loopback")
        self.host,self.port=host,port

    def __call__(self,device,ts,sig,body):
        c=http.client.HTTPConnection(self.host,self.port,timeout=8)
        try:
            c.request("POST",ROUTE,body,dict(zip(HEADERS,(device,ts,sig))))
            r=c.getresponse()
            # No response body is needed; never relay core error text.
            return r.status if r.status in (200,204,400,401,403,409,413,503) else 503
        except (OSError,http.client.HTTPException):
            return 503
        finally:
            c.close()

def handle(handler,accept):
    handler.close_connection=True
    if handler.path!=ROUTE or accept is None:
        return reply(handler,404)
    try:
        handler.connection.settimeout(3)
        args=request_body(handler)
        status=accept(*args)
    except Reject as e:
        status=e.status
    except (OSError,ValueError):
        status=400
    reply(handler,status)
