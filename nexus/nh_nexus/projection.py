"""Explicit operational-data projection; unknown values are never copied.

The boundary is intentionally lossy. It does not claim cryptographic identity
for C5 data. Existing database files/backups are not retroactively scrubbed.
"""
from __future__ import annotations
import re
import math

NAME=re.compile(r"[A-Za-z0-9][A-Za-z0-9_-]{0,63}\Z")
BOOT=re.compile(r"[0-9a-fA-F]{8}|[0-9a-f]{32}|(?:ble|legacy):[0-9a-f]{32}")
FW=re.compile(r"v[0-9]+\.[0-9]+(?:\.[0-9]+)?(?:-[A-Za-z0-9-]{1,40})?")
TOKEN=re.compile(r"[0-9a-fA-F]{8}-[0-9]{1,10}")
CODE="OK BUSY UNSUPPORTED TIMEOUT INVALID DENIED RADIO_FAULT PARTIAL ERROR"
OPS="caps status start poll page cancel version ping zb.scan zb.energy th.scan th.energy"
PROFILE="zigbee thread wexp legacy"
FEATURES={"zb.scan","zb.energy","zb.devices","zb.neighbors","zb.reports","th.scan","th.energy","th.neighbors","th.routers","th.addrs","th.br","wifi.scan"}
def match(pattern):
    return lambda v:type(v) is str and pattern.fullmatch(v) is not None
def choices(s):
    vals=set(s.split())
    return lambda v:type(v) is str and v in vals
def number(lo,hi):
    return lambda v:type(v) is int and lo<=v<=hi
def real(lo,hi):
    return lambda v:type(v) in (int,float) and lo<=v<=hi and (type(v) is int or math.isfinite(v))
def boolean(v):return type(v) is bool
counter=number(0,2**63-1)
gauge=number(0,2**32-1)
rssi=number(-127,0)
fw=match(FW)
boot=match(BOOT)
token=match(TOKEN)
profile=choices(PROFILE)
code=choices(CODE)
operation=choices(OPS)
def features(v):
    # Only explicitly reviewed capabilities. Do not persist arbitrary text.
    return type(v) is str and len(v)<=256 and all(x in FEATURES for x in re.split(r"[, ]+",v) if x)
def project(obj,spec):
    if type(obj) is not dict:return {},1
    out={k:v for k,v in obj.items() if k in spec and spec[k](v)}
    return out,len(obj)-len(out)

RECORDS={
 "caps":{"schema":number(1,1),"profile":profile,"fw":fw,"boot":boot,
         "proto":choices("zb th none"),"features":features,"auth":choices("hmac-sha256-64"),
         "key":boolean,"ctr":counter,"auth_fails":gauge,"auth_locked_ms":gauge},
 "status":{"gov":choices("BOOT READY RUNNING STOPPING FAULT RECOVERY"),"owner":choices("NONE WIFI_DIAG ZIGBEE THREAD"),
           "job":token,"admits":gauge,"denials":gauge,"heap":gauge,"heap_min":gauge,"heap_blk":gauge,"psram":gauge,"reset":gauge},
 "wifi":{"up":boolean,"rssi":rssi,"ch":number(0,196),"reconnects":gauge,"reason":gauge,"coex":boolean},
 "zb.state":{"stack":choices("fault ready init"),"role":choices("zc"),"net":choices("forming formed none"),
             "ch":number(11,26),"permit":boolean,"devices":gauge},
 "th.state":{"stack":choices("fault ready init"),"role":choices("disabled detached child router leader"),
             "dataset":boolean,"ifup":boolean,"ch":number(11,26),"br":boolean},
 "job":{"job":token,"op":operation,"state":choices("running done failed cancelled expired"),
        "code":code,"records":gauge,"pages":gauge,"age":gauge,"mut":boolean},
 "page":{"page":gauge,"pages":gauge,"total":gauge},
 "zb.net":{"ch":number(11,26),"rssi":rssi,"permit":boolean,"rcap":boolean,"ecap":boolean,"beacon_req":boolean},
 "th.net":{"ch":number(11,26),"rssi":rssi,"native_comm":boolean},
 "zb.ed":{"ch":number(11,26),"max_rssi":rssi},
 "th.ed":{"ch":number(11,26),"max_rssi":rssi},
 "err":{"code":code},
}
HEADER={"v":number(1,1),"t":choices("hdr"),"op":operation,"ok":boolean,"code":code,"boot":boot,
        "seq":counter,"up":counter,"fw":fw,"profile":profile}
TELEMETRY={"transport":choices("ble legacy_tcp"),"schema":number(1,1),"flags":number(0,255),
           "device_sequence":number(0,65535),"device_uptime_s":gauge,"rssi_dbm":rssi,
           "heap_free":gauge,"heap_min":gauge,"uptime_s":gauge,"reset_reason":gauge,
           "firmware":fw,"rtt_ms":real(0,120000),"sequence":counter}
COMMAND=re.compile(r"(?:PING|VERSION|VERSION/PING|MESH (?:CAPS|STATUS|START (?:ZB|TH) (?:SCAN|ENERGY)|(?:POLL|CANCEL) [0-9A-Fa-f]{8}-[0-9]{1,10}|PAGE [0-9A-Fa-f]{8}-[0-9]{1,10} [0-9]{1,3}|ZB (?:DEVICES|NEIGHBORS|REPORTS)(?: [0-9]{1,2})?|TH (?:NEIGHBORS|ROUTERS|ADDRS|BR)(?: [0-9]{1,2})?))")
def command(v):
    return v if type(v) is str and COMMAND.fullmatch(v) else "UNCLASSIFIED"

def record(obj):
    if type(obj) is not dict or type(obj.get("t")) is not str or obj["t"] not in RECORDS:
        return None,len(obj) if type(obj) is dict else 1
    t=obj["t"]
    out,n=project(obj,{"t":choices(t),**RECORDS[t]})
    return out,n

def records(items):
    out=[];dropped=0
    if type(items) is not list:return out,1
    for item in items:
        r,n=record(item);dropped+=n
        if r is not None:out.append(r)
    return out,dropped

def header(obj):return project(obj,HEADER)[0]
def telemetry(obj):return project(obj,TELEMETRY)[0]
def diagnostic(_):return "TRANSPORT_ERROR"
def observation(obj):
    # Historical rows are projected again before publication/export.
    if not match(NAME)(obj.get("source")) or not boot(obj.get("boot_id")) or not counter(obj.get("sequence")):
        return None
    if not real(0,2**53)(obj.get("received_at")):return None
    out={k:obj[k] for k in ("source","boot_id","sequence","received_at")}
    out["command"]=command(obj.get("command"))
    out["ok"]=obj.get("ok") is True
    for k,check in (("mcu_uptime_ms",counter),("op",operation),("code",code),("fw",fw),("profile",profile)):
        out[k]=obj.get(k) if check(obj.get(k)) else None
    out["detail"]=None  # compatibility shape, not free text
    out["records"]=records(obj.get("records"))[0]
    return out
def published_observation(obj):
    out=observation(obj)
    if out is None:return None
    out.pop("detail",None)
    return {"schema":"NH-PUB-OBS-1","obs_id":f'{out["source"]}/{out["boot_id"]}/{out["sequence"]}',**out}
def job(obj):
    if not match(NAME)(obj.get("source")) or not boot(obj.get("boot_id")) or not token(obj.get("token")):
        return None
    out={k:obj[k] for k in ("source","boot_id","token")}
    for k,check in (("op",operation),("state",choices("running done failed cancelled expired")),("code",code),("records",gauge),
                    ("first_seen",real(0,2**53)),("last_seen",real(0,2**53))):
        out[k]=obj.get(k) if check(obj.get(k)) else None
    out.update(args=None,detail=None,mutation=1 if obj.get("mutation")==1 else 0)
    return out

def published_job(obj):
    out=job(obj)
    if out is None or not number(1,2**63-1)(obj.get("event_seq")):return None
    out.pop("args",None);out.pop("detail",None)
    identity=f'{out["source"]}/{out["boot_id"]}/{out["token"]}'
    event=obj["event_seq"]
    return {"schema":"NH-PUB-JOB-1","job_id":identity,"event_seq":event,
            "event_id":identity+"/"+str(event),**out}
