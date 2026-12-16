"""Loopback-only view of authenticated, persisted PHOSPHOR health records."""
import math
import sqlite3
import time
from contextlib import closing
from pathlib import Path
from .ingest_health import parse,Reject,DEVICE

TTL=900

def age_entry(entry,now):
    if "received_at" not in entry:return
    at=entry["received_at"]
    age=max(0,now-at)
    entry["receipt_age_s"]=round(age,1)
    entry["state"]="clock_uncertain" if at>now+5 else ("fresh" if age<=TTL else "stale")

def health_view(path,devices,now=None):
    now=time.time() if now is None else now
    labels=sorted({d for d in devices if isinstance(d,str) and DEVICE.fullmatch(d)})
    if len(labels)>32:raise ValueError("health device enrollment limit")
    out={d:{"state":"unobserved","fresh_for_s":TTL} for d in labels}
    if not labels:return out
    p=Path(path)
    if not p.is_file():
        return {d:{"state":"unavailable","fresh_for_s":TTL} for d in labels}
    try:
        with closing(sqlite3.connect(p.resolve().as_uri()+"?mode=ro",uri=True,timeout=.5)) as db:
            for device in labels:
                row=db.execute("SELECT boot_id,seq,received_at,CASE WHEN length(record)<=2048 THEN record END FROM device_health WHERE device=? ORDER BY received_at DESC,rowid DESC LIMIT 1",(device,)).fetchone()
                if row is None:continue
                boot,seq,at,raw=row
                try:
                    if type(at) not in (int,float) or not math.isfinite(at) or at<0 or not isinstance(raw,str):
                        raise ValueError("invalid stored record")
                    r=parse(raw.encode("utf-8"),device)
                    if r["boot_id"]!=boot or r["seq"]!=seq:raise ValueError("identity mismatch")
                except (Reject,ValueError,TypeError,UnicodeError):
                    out[device]={"state":"invalid","fresh_for_s":TTL}
                    continue
                entry={"received_at":at,"fresh_for_s":TTL,"boot_id":boot,"sequence":seq,
                       "provenance":"authenticated_stored_health",
                       "data":{k:r[k] for k in ("fw","uptime_s","reset_reason","heap_min_free","battery","charge","power_profile","radio","gnss","dropped")}}
                if "metrics" in r:entry["data"]["metrics"]=r["metrics"]
                age_entry(entry,now)
                out[device]=entry
    except (sqlite3.Error,OSError):
        return {d:{"state":"unavailable","fresh_for_s":TTL} for d in labels}
    return out
