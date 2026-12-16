"""NH-HEALTH-1: strict validation and atomic, persistent replay protection.

Core-side primitive; deliberately not bound to a network socket. A trusted
handoff must supply the original signed bytes and independently checked time.
Keys are supplied by the operator, never stored in this database.
"""
from __future__ import annotations
import hashlib
import hmac
import json
import re
import sqlite3
import time

MAX_BODY = 2048
SKEW_S = 300
DEVICE = re.compile(r"[a-z0-9][a-z0-9-]{0,63}\Z")
BOOT = re.compile(r"[0-9a-f]{32}\Z")
FW = re.compile(r"[A-Za-z0-9][A-Za-z0-9._-]{0,31}\Z")
HEX = re.compile(r"sha256=[0-9a-f]{64}\Z")
TS = re.compile(r"[0-9]{1,12}\Z")


class Reject(Exception):
    def __init__(self, status, reason):
        super().__init__(reason)
        self.status = status


def canonical(device, ts, body, method="POST", path="/v1/health"):
    return "\n".join(("NH-HEALTH-1", method, path, device, ts,
                      hashlib.sha256(body).hexdigest())).encode("ascii")


def verify(device, ts, sig, body, keys, now, *, synchronized):
    if type(body) is not bytes or len(body) > MAX_BODY:
        raise Reject(413, "body size")
    if not isinstance(device, str) or not DEVICE.fullmatch(device) or device not in keys:
        raise Reject(403, "device not enrolled")
    if not synchronized:
        raise Reject(503, "clock unverified")
    key = keys[device]
    if type(key) is not bytes or len(key) != 32:
        raise Reject(503, "key configuration")
    if not isinstance(ts, str) or not TS.fullmatch(ts) or abs(now-int(ts)) > SKEW_S:
        raise Reject(401, "timestamp")
    if not isinstance(sig, str) or not HEX.fullmatch(sig):
        raise Reject(401, "signature")
    want = "sha256=" + hmac.new(key, canonical(device, ts, body), hashlib.sha256).hexdigest()
    if not hmac.compare_digest(want, sig):
        raise Reject(401, "signature")


def _pairs(pairs):
    result = {}
    for k,v in pairs:
        if k in result:
            raise ValueError("duplicate JSON key")
        result[k] = v
    return result


def _constant(_):
    raise ValueError("nonfinite JSON")


def exact(obj, names):
    if type(obj) is not dict or set(obj) != set(names.split()):
        raise ValueError("unexpected fields")


def integer(v, lo=0, hi=2**32-1):
    if type(v) is not int or not lo <= v <= hi:
        raise ValueError("counter range")


def enum(v, allowed):
    if type(v) is not str or v not in allowed.split():
        raise ValueError("enum")


def parse(body, device):
    try:
        if len(body) > MAX_BODY:
            raise Reject(413,"body size")
        r = json.loads(body.decode("utf-8"), object_pairs_hook=_pairs, parse_constant=_constant)
        required="schema device boot_id seq fw uptime_s reset_reason heap_min_free battery charge power_profile radio gnss dropped"
        exact(r,required+(" metrics" if type(r) is dict and "metrics" in r else ""))
        if r["schema"] != "NH-HEALTH-1" or r["device"] != device:
            raise ValueError("identity mismatch")
        if not isinstance(r["boot_id"],str) or not BOOT.fullmatch(r["boot_id"]):
            raise ValueError("boot")
        if not isinstance(r["fw"],str) or not FW.fullmatch(r["fw"]):
            raise ValueError("firmware")
        integer(r["seq"],1)
        integer(r["uptime_s"],0,2**31-1)
        integer(r["heap_min_free"])
        integer(r["dropped"])
        enum(r["reset_reason"],"POWERON SW PANIC BROWNOUT WDT OTHER")
        enum(r["charge"],"UNKNOWN")
        # CHARGE_ONLY is never permitted to transmit a record.
        enum(r["power_profile"],"NORMAL ECO")
        b=r["battery"]
        if type(b) is not dict or type(b.get("available")) is not bool:
            raise ValueError("battery")
        exact(b,"available mv" if b["available"] else "available")
        if b["available"]:
            integer(b["mv"],2500,4500)
        radio=r["radio"]
        exact(radio,"profile tx rx cad_busy faults")
        enum(radio["profile"],"OFF LORA MESHCORE MESHTASTIC")
        for k in ("tx","rx","cad_busy","faults"):
            if radio[k] is not None:integer(radio[k])
        gnss=r["gnss"]
        exact(gnss,"sats_seen cno_max_dbhz")
        if gnss["sats_seen"] is not None:integer(gnss["sats_seen"],0,255)
        if gnss["cno_max_dbhz"] is not None:integer(gnss["cno_max_dbhz"],0,99)
        if "metrics" in r:
            m=r["metrics"]
            exact(m,"heap_free cpu_mhz cpu0_pct cpu1_pct")
            integer(m["heap_free"])
            if m["cpu_mhz"] not in (80,160,240) or type(m["cpu_mhz"]) is not int:raise ValueError("CPU clock")
            for k in ("cpu0_pct","cpu1_pct"):
                if m[k] is not None:integer(m[k],0,100)
        return r
    except (ValueError,TypeError,KeyError,RecursionError,UnicodeError):
        raise Reject(400,"invalid health schema") from None


DDL = """
CREATE TABLE IF NOT EXISTS health_seq(
 device TEXT NOT NULL, boot_id TEXT NOT NULL, last_seq INTEGER NOT NULL,
 last_hash TEXT NOT NULL, PRIMARY KEY(device,boot_id));
CREATE TABLE IF NOT EXISTS device_health(
 device TEXT NOT NULL, boot_id TEXT NOT NULL, seq INTEGER NOT NULL,
 received_at REAL NOT NULL, body_hash TEXT NOT NULL, record TEXT NOT NULL,
 PRIMARY KEY(device,boot_id,seq));
CREATE INDEX IF NOT EXISTS device_health_received ON device_health(received_at);
CREATE INDEX IF NOT EXISTS device_health_latest ON device_health(device,received_at DESC);
"""


class HealthStore:
    def __init__(self, path, *, clock=time.time, max_boots=4096, max_rows=100000):
        self.clock=clock
        self.max_boots=max_boots
        self.max_rows=max_rows
        self.db=sqlite3.connect(path,timeout=5,isolation_level=None)
        self.db.execute("PRAGMA journal_mode=WAL")
        self.db.execute("PRAGMA synchronous=FULL")
        self.db.executescript(DDL)

    def close(self):
        self.db.close()

    def accept(self, device, ts, sig, body, keys, *, synchronized=False, allow_new=True):
        now=self.clock()
        verify(device,ts,sig,body,keys,now,synchronized=synchronized)
        r=parse(body,device)
        boot,seq=r["boot_id"],r["seq"]
        digest=hashlib.sha256(body).hexdigest()
        db=self.db
        db.execute("BEGIN IMMEDIATE")
        try:
            high=db.execute("SELECT last_seq,last_hash FROM health_seq WHERE device=? AND boot_id=?",(device,boot)).fetchone()
            if high and seq<=high[0]:
                old=(high[1],) if seq==high[0] else db.execute(
                    "SELECT body_hash FROM device_health WHERE device=? AND boot_id=? AND seq=?",(device,boot,seq)).fetchone()
                if not old or not hmac.compare_digest(old[0],digest):
                    raise Reject(409,"sequence conflict or expired retry")
                db.execute("COMMIT")
                return 200
            if not allow_new:
                raise Reject(503,"storage admission paused")
            if not high and db.execute("SELECT COUNT(*) FROM health_seq WHERE device=?",(device,)).fetchone()[0]>=self.max_boots:
                raise Reject(503,"boot ledger full")
            if db.execute("SELECT COUNT(*) FROM device_health").fetchone()[0]>=self.max_rows:
                raise Reject(503,"health history full")
            db.execute("INSERT INTO device_health VALUES(?,?,?,?,?,?)",(device,boot,seq,now,digest,json.dumps(r,sort_keys=True,separators=(",",":"))))
            db.execute("INSERT INTO health_seq VALUES(?,?,?,?) ON CONFLICT(device,boot_id) DO UPDATE SET last_seq=excluded.last_seq,last_hash=excluded.last_hash",(device,boot,seq,digest))
            db.execute("COMMIT")
            return 204
        except BaseException:
            if db.in_transaction:
                db.execute("ROLLBACK")
            raise

    def prune(self, days=30, limit=1000):
        # Retention never deletes replay high-water marks; older duplicate
        # bodies no longer available are refused, not reinserted.
        return self.db.execute("DELETE FROM device_health WHERE rowid IN (SELECT rowid FROM device_health WHERE received_at<? ORDER BY received_at LIMIT ?)",(self.clock()-days*86400,limit)).rowcount
