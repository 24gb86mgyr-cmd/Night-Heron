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
import tomllib
from contextlib import closing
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

def doctor(cfg, *, network=False, mqtt_acl=False):
    """Return fixed-label checks; optional VERSION and disposable ACL probe."""
    from .service import db_path,targets_from
    checks=[]
    def add(n,status,msg,details=None):
        item={"id":f"C-{n:02d}","status":status,"message":msg}
        if details is not None:item["details"]=details
        checks.append(item)
    try:
        validate(cfg)
        b=Budget(cfg.get("storage",{}))
        deadline=float(cfg["nexus"].get("response_deadline_s",15))
        retention=float(cfg["nexus"].get("retention_days",90))
        if not math.isfinite(deadline) or not 1<=deadline<=45 or not math.isfinite(retention) or retention<=0:raise ValueError()
        targets=targets_from(cfg)
        mq=cfg.get("mqtt",{})
        if mq.get("protocol","5") not in ("5","3.1.1"):raise ValueError()
        if mq.get("enabled") and not 1<=int(mq.get("port",1883))<=65535:raise ValueError()
        hi=cfg.get("health_ingest",{})
        if hi.get("enabled") and (not isinstance(hi.get("key_files"),dict) or not 1<=len(hi["key_files"])<=32):raise ValueError()
        unknown=set(cfg)-{"nexus","health","sentinel","mqtt","centinel","ble_journal","storage","fourcast","doctor","health_ingest"}
        add(1,"WARN" if unknown else "PASS","Unknown top-level configuration sections" if unknown else "Core configuration validated")
    except (ValueError,TypeError,KeyError,OverflowError):
        add(1,"FAIL","Invalid core configuration")
        return 2,checks
    mq=cfg.get("mqtt",{})
    paths=[]
    if mq.get("enabled"):
        paths.append(mq.get("password_file") if mq.get("username") else None)
    if cfg.get("health_ingest",{}).get("enabled"):
        paths.extend(cfg["health_ingest"].get("key_files",{}).values())
    if paths:
        try:
            group=grp.getgrnam("nightheron").gr_gid
            ok=all(p and stat.S_ISREG(os.lstat(p).st_mode) and stat.S_IMODE(os.lstat(p).st_mode)==0o640 and os.lstat(p).st_uid==0 and os.lstat(p).st_gid==group for p in paths)
        except (OSError,KeyError,TypeError):ok=False
        add(2,"PASS" if ok else "FAIL","Credential file permissions checked; values not read")
    else:add(2,"WARN","No enabled credential-backed service checked")
    synced=synchronized()
    add(3,"PASS" if synced else "FAIL" if cfg.get("health_ingest",{}).get("enabled") else "WARN","Actual NTP synchronization checked")
    path=db_path(cfg)
    if path.is_file():
        try:
            files=[path]
            if cfg.get("health_ingest",{}).get("enabled"):
                files.append(path.with_name("device-health.sqlite"))
            ok=True
            for filename in files:
                if not filename.is_file():ok=False;continue
                with closing(sqlite3.connect(filename.resolve().as_uri()+"?mode=ro",uri=True,timeout=2)) as db:
                    ok=ok and db.execute("PRAGMA quick_check").fetchone()==("ok",)
            space=b.space(path)
            ok=ok and space["free_bytes"]>=b.min_free and space["bytes"]<b.max_bytes
            add(4,"PASS" if ok else "FAIL","SQLite read-only quick_check and aggregate space checked",space)
        except (OSError,sqlite3.Error):add(4,"FAIL","SQLite read-only check failed")
    else:add(4,"WARN","Database not initialized; no file created")
    if mqtt_acl:
        from .acl_probe import probe_acl
        acl=cfg.get("doctor",{}).get("acl_file",Path(__file__).resolve().parents[1]/"mosquitto/night-heron.acl.example")
        try:ok=probe_acl(acl)
        except (OSError,ValueError,RuntimeError,subprocess.SubprocessError,ImportError,sqlite3.Error):ok=False
        add(5,"PASS" if ok else "FAIL","Disposable loopback MQTT 5 ACL: authenticated positive delivery and denied reader publication; configured broker not contacted")
    else:
        add(5,"WARN","MQTT ACL probe not run; use --mqtt-acl for disposable broker")
    if network and targets:
        good=True
        for t in targets:
            try:
                r=t.sentinel.call("VERSION",deadline=3)
                from .projection import fw
                versions=[x[len("ESP32-C5 BRIDGE VERSION: "):] for x in r.lines if x.startswith("ESP32-C5 BRIDGE VERSION: ")]
                good &= bool((r.header and r.header.get("v")==1 and r.ok and fw(r.header.get("fw"))) or (len(versions)==1 and fw(versions[0])))
            except (ValueError,OSError,nhmesh.FrameError):good=False
        add(6,"PASS" if good else "FAIL","Read-only framed VERSION probe")
    else:add(6,"WARN","SENTINEL VERSION not run; use --network")
    wc=cfg.get("fourcast",{})
    weather_loaded=False
    try:
        external=cfg.get("doctor",{}).get("fourcast_config")
        if external:
            with open(external,"rb") as f:wc=tomllib.load(f)["fourcast"]
        weather_loaded=bool(wc)
        ip=ipaddress.ip_address(cfg["health"]["bind"])
        port=int(cfg["health"]["port"])
        ok=ip.is_loopback and 1<=port<=65535
        if mq.get("enabled"):
            host=mq.get("host","127.0.0.1")
            try:loop=ipaddress.ip_address(host).is_loopback
            except ValueError:loop=host=="localhost"
            ok=ok and (loop or mq.get("tls") is True)
        if weather_loaded:
            gw=ipaddress.ip_address(wc.get("bind","127.0.0.1"))
            gp=int(wc.get("port",8788))
            peers=[ipaddress.ip_address(x) for x in wc.get("allowed_clients",[])]
            ok=ok and not gw.is_unspecified and (gw.is_loopback or (gw.is_private and bool(peers))) and 1<=gp<=65535
            ok=ok and all(not x.is_unspecified and (x.is_private or x.is_loopback) for x in peers)
            if gw==ip:ok=ok and gp!=port
            if cfg.get("health_ingest",{}).get("enabled"):
                ok=ok and ip==ipaddress.ip_address("127.0.0.1") and wc.get("health_core_port")==port
        elif cfg.get("health_ingest",{}).get("enabled"):ok=False
    except (OSError,KeyError,ValueError,TypeError):ok=False
    add(7,"PASS" if ok and weather_loaded else "WARN" if ok else "FAIL","Core/gateway bind, peer and handoff policy checked; no bind or production broker contact attempted")
    try:
        u=pwd.getpwnam("nightheron").pw_uid
        ok=os.geteuid()==u and path.parent.stat().st_uid==u
    except (KeyError,OSError):ok=False
    add(8,"PASS" if ok else "WARN","Current UID and state directory ownership checked")
    details={}
    try:
        for line in Path("/proc/meminfo").read_text().splitlines():
            k,_,v=line.partition(":")
            if k in ("MemAvailable","SwapTotal","SwapFree"):
                details[k+"_kib"]=int(v.split()[0])
        temps=[]
        for p in Path("/sys/class/thermal").glob("thermal_zone*/temp"):
            try:
                v=int(p.read_text().strip())/1000
                if -40<=v<=200:temps.append(v)
            except (OSError,ValueError):continue
        if temps:details["max_thermal_zone_c"]=max(temps)
        ok="MemAvailable_kib" in details and bool(temps)
    except (OSError,ValueError,IndexError):ok=False
    add(9,"PASS" if ok else "WARN","Actual Linux memory, swap and available thermal-zone measurements",details)
    try:
        from .fourcast import Fetcher
        Fetcher(wc.get("contact"))
        if wc.get("zcta_file"):
            with open(wc["zcta_file"],encoding="utf-8-sig") as f:
                cols=set(x.strip() for x in f.readline().split("\t"))
            ok={"GEOID","INTPTLAT","INTPTLONG"}<=cols
        else:ok=False
    except (ValueError,OSError,TypeError):ok=False
    add(10,"PASS" if ok else "WARN","Weather User-Agent configuration and local ZIP table header checked; no provider request")
    dc=cfg.get("doctor",{})
    for n,key,label in ((11,"firmware","Firmware image"),(12,"backup","Backup")):
        item=dc.get(key,{})
        if not item.get("path") or not item.get("sha256"):
            add(n,"WARN",label+" digest not configured")
        else:
            try:
                ok=digest(item["path"])==item["sha256"].lower()
                if ok and key=="backup":
                    with closing(sqlite3.connect(Path(item["path"]).resolve().as_uri()+"?mode=ro",uri=True,timeout=2)) as db:
                        ok=db.execute("PRAGMA quick_check").fetchone()==("ok",)
            except (OSError,AttributeError,TypeError,sqlite3.Error):ok=False
            add(n,"PASS" if ok else "FAIL",label+" checksum"+(" and SQLite quick_check" if key=="backup" else "")+" checked; physical deployment or restore rehearsal remains separate")
    return (2 if any(c["status"]=="FAIL" for c in checks) else 1 if any(c["status"]=="WARN" for c in checks) else 0),checks
