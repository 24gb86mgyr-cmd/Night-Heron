"""Non-destructive commissioning checks. No credentials or exception strings in output."""
from __future__ import annotations
import hashlib
import ipaddress
import math
import os
import pwd
import grp
import sqlite3
import stat
import subprocess
from pathlib import Path

from . import nhmesh
from .convergence import validate
from .storage_budget import Budget

def synchronized():
    try:
        r=subprocess.run(["timedatectl","show","-p","NTPSynchronized","--value"],capture_output=True,text=True,timeout=3)
        return r.returncode==0 and r.stdout.strip()=="yes"
    except (OSError,subprocess.TimeoutExpired):
        return False

def digest(path):
    h=hashlib.sha256()
    with open(path,"rb") as f:
        for chunk in iter(lambda:f.read(65536),b""):
            h.update(chunk)
    return h.hexdigest()

def doctor(cfg, *, network=False):
    """Return fixed-label checks; optional VERSION only, no MQTT writes."""
    from .service import db_path,targets_from
    checks=[]
    def add(n,status,msg):checks.append({"id":f"C-{n:02d}","status":status,"message":msg})
    try:
        validate(cfg)
        b=Budget(cfg.get("storage",{}))
        deadline=float(cfg["nexus"].get("response_deadline_s",15))
        retention=float(cfg["nexus"].get("retention_days",90))
        if not math.isfinite(deadline) or not 1<=deadline<=45 or not math.isfinite(retention) or retention<=0:raise ValueError()
        targets=targets_from(cfg)
        unknown=set(cfg)-{"nexus","health","sentinel","mqtt","centinel","ble_journal","storage","fourcast","doctor","health_ingest"}
        add(1,"WARN" if unknown else "PASS","Unknown top-level configuration sections" if unknown else "Core configuration validated")
    except (ValueError,TypeError,KeyError,OverflowError):
        add(1,"FAIL","Invalid core configuration")
        return 2,checks
    mq=cfg.get("mqtt",{})
    paths=[]
    if mq.get("enabled") and mq.get("username"):
        paths.append(mq.get("password_file"))
    if cfg.get("health_ingest",{}).get("enabled"):
        paths.extend(cfg["health_ingest"].get("key_files",{}).values())
    if paths:
        try:
            group=grp.getgrnam("nightheron").gr_gid
            ok=all(p and stat.S_ISREG(os.lstat(p).st_mode) and stat.S_IMODE(os.lstat(p).st_mode)==0o640 and os.lstat(p).st_uid==0 and os.lstat(p).st_gid==group for p in paths)
        except (OSError,KeyError,TypeError):ok=False
        add(2,"PASS" if ok else "FAIL","Credential file permissions checked; values not read")
    else:add(2,"WARN","No enabled credential-backed service checked")
    add(3,"PASS" if synchronized() else "WARN","NTP synchronization checked")
    path=db_path(cfg)
    if path.is_file():
        try:
            db=sqlite3.connect(path.resolve().as_uri()+"?mode=ro",uri=True,timeout=2)
            try:ok=db.execute("PRAGMA quick_check").fetchone()==("ok",)
            finally:db.close()
            space=b.space(path)
            ok=ok and space["free_bytes"]>=b.min_free and space["bytes"]<b.max_bytes
            add(4,"PASS" if ok else "FAIL","SQLite quick_check and space budget checked")
        except (OSError,sqlite3.Error):add(4,"FAIL","SQLite read-only check failed")
    else:add(4,"WARN","Database not initialized; no file created")
    add(5,"WARN","MQTT ACL probe not run" if mq.get("enabled") else "MQTT disabled; no ACL test")
    if network and targets:
        good=True
        for t in targets:
            try:
                r=t.sentinel.call("VERSION",deadline=3)
                good &= bool(r.ok or any(x.startswith("ESP32-C5 BRIDGE VERSION: v") for x in r.lines))
            except (ValueError,OSError,nhmesh.FrameError):good=False
        add(6,"PASS" if good else "FAIL","Read-only framed VERSION probe")
    else:add(6,"WARN","SENTINEL VERSION not run; use --network")
    try:
        ip=ipaddress.ip_address(cfg["health"]["bind"])
        port=int(cfg["health"]["port"])
        ok=ip.is_loopback and 0<=port<=65535
    except (KeyError,ValueError,TypeError):ok=False
    add(7,"PASS" if ok else "FAIL","Core loopback configuration checked; no bind attempted")
    try:
        u=pwd.getpwnam("nightheron").pw_uid
        ok=os.geteuid()==u and path.parent.stat().st_uid==u
    except (KeyError,OSError):ok=False
    add(8,"PASS" if ok else "WARN","Current UID and state directory ownership checked")
    try:
        info=Path("/proc/meminfo").read_text()
        thermal=list(Path("/sys/class/thermal").glob("thermal_zone*/temp"))
        ok="MemAvailable:" in info and any(p.is_file() for p in thermal)
    except OSError:ok=False
    add(9,"PASS" if ok else "WARN","Linux memory and thermal interfaces checked")
    wc=cfg.get("fourcast",{})
    ok=bool(wc.get("contact")) and bool(wc.get("zcta_file")) and Path(wc["zcta_file"]).is_file()
    add(10,"PASS" if ok else "WARN","Weather configuration presence only; no provider request")
    dc=cfg.get("doctor",{})
    for n,key,label in ((11,"firmware","Firmware image"),(12,"backup","Backup")):
        item=dc.get(key,{})
        if not item.get("path") or not item.get("sha256"):
            add(n,"WARN",label+" digest not configured")
        else:
            try:ok=digest(item["path"])==item["sha256"].lower()
            except (OSError,AttributeError,TypeError):ok=False
            add(n,"PASS" if ok else "FAIL",label+" checksum checked; not a physical deployment or restore test")
    return (2 if any(c["status"]=="FAIL" for c in checks) else 1 if any(c["status"]=="WARN" for c in checks) else 0),checks
