"""CHRONICLE: durable SQLite (WAL) history for NEXUS.

Every NH-MESH reply is stored once, keyed by (source, boot_id, sequence) from
its header record, so retries, QoS 1 redelivery and restored exports never
duplicate an observation. Wall-clock receipt time (received_at, Unix seconds
on NEXUS) is stored separately from the C5's own uptime (mcu_uptime_ms).
"""
from __future__ import annotations

import json
import os
import sqlite3
import time
from pathlib import Path
from typing import Iterable, Iterator
from . import projection as privacy

EXPORT_SCHEMA = "NH-CHRONICLE-EXPORT-1"

# Field names that must never leave NEXUS as values, whatever a future firmware
# sends. NH-MESH v1 records carry none of these (keys are reported as presence
# booleans only), so this is defence in depth for exports and MQTT.
SECRET_FIELDS = {"key", "network_key", "netkey", "pskc", "psk", "dataset", "tlvs", "password", "pass", "secret"}

MIGRATIONS: list[tuple[int, str]] = [
    (1, """
CREATE TABLE observations(
  id            INTEGER PRIMARY KEY,
  source        TEXT    NOT NULL,
  boot_id       TEXT    NOT NULL,
  sequence      INTEGER NOT NULL,
  received_at   REAL    NOT NULL,
  mcu_uptime_ms INTEGER,
  command       TEXT    NOT NULL,
  op            TEXT,
  ok            INTEGER NOT NULL,
  code          TEXT,
  detail        TEXT,
  fw            TEXT,
  profile       TEXT,
  records       TEXT    NOT NULL,
  published     INTEGER NOT NULL DEFAULT 0,
  UNIQUE(source, boot_id, sequence)
);
CREATE INDEX observations_received ON observations(received_at);
CREATE INDEX observations_unpublished ON observations(published) WHERE published = 0;
CREATE TABLE jobs(
  source      TEXT NOT NULL,
  token       TEXT NOT NULL,
  boot_id     TEXT NOT NULL,
  op          TEXT,
  args        TEXT,
  state       TEXT,
  code        TEXT,
  detail      TEXT,
  records     INTEGER,
  mutation    INTEGER NOT NULL DEFAULT 0,
  first_seen  REAL NOT NULL,
  last_seen   REAL NOT NULL,
  published   INTEGER NOT NULL DEFAULT 0,
  PRIMARY KEY(source, token)
);
CREATE INDEX jobs_unpublished ON jobs(published) WHERE published = 0;
CREATE TABLE transport_events(
  id          INTEGER PRIMARY KEY,
  source      TEXT NOT NULL,
  at          REAL NOT NULL,
  command     TEXT NOT NULL,
  error       TEXT NOT NULL
);
CREATE INDEX transport_events_at ON transport_events(at);
CREATE TABLE telemetry(
  source      TEXT    NOT NULL,
  boot_id     TEXT    NOT NULL,
  sequence    INTEGER NOT NULL,
  received_at REAL    NOT NULL,
  sample      TEXT    NOT NULL,
  PRIMARY KEY(source, boot_id, sequence)
);
CREATE INDEX telemetry_received ON telemetry(received_at);
CREATE TABLE ingest_cursor(name TEXT PRIMARY KEY, position INTEGER NOT NULL);
"""),
    (2, """
ALTER TABLE jobs RENAME TO jobs_v1;
DROP INDEX jobs_unpublished;
CREATE TABLE jobs(
 source TEXT NOT NULL, token TEXT NOT NULL, boot_id TEXT NOT NULL,
 op TEXT, args TEXT, state TEXT, code TEXT, detail TEXT, records INTEGER,
 mutation INTEGER NOT NULL DEFAULT 0, first_seen REAL NOT NULL, last_seen REAL NOT NULL,
 published INTEGER NOT NULL DEFAULT 0, event_seq INTEGER NOT NULL DEFAULT 1,
 PRIMARY KEY(source,boot_id,token));
INSERT INTO jobs(source,token,boot_id,op,args,state,code,detail,records,mutation,first_seen,last_seen,published)
 SELECT source,token,boot_id,op,args,state,code,detail,records,mutation,first_seen,last_seen,published FROM jobs_v1;
DROP TABLE jobs_v1;
CREATE INDEX jobs_unpublished ON jobs(published) WHERE published=0;
"""),
]


def sanitize(value):
    """Removes secret-named string fields from a record tree."""
    if isinstance(value, dict):
        return {k: sanitize(v) for k, v in value.items()
                if not (k.lower() in SECRET_FIELDS and isinstance(v, str))}
    if isinstance(value, list):
        return [sanitize(v) for v in value]
    return value


class Chronicle:
    def __init__(self, path: str | os.PathLike, clock=time.time):
        self.path = str(path)
        self.clock = clock
        Path(self.path).parent.mkdir(parents=True, exist_ok=True)
        self.db = sqlite3.connect(self.path, timeout=10, isolation_level=None, check_same_thread=False)
        self.db.execute("PRAGMA journal_mode=WAL")
        self.db.execute("PRAGMA synchronous=NORMAL")
        self.db.execute("PRAGMA foreign_keys=ON")
        self.migrate()

    # ---- schema --------------------------------------------------------------
    def version(self) -> int:
        return self.db.execute("PRAGMA user_version").fetchone()[0]

    def migrate(self) -> int:
        current = self.version()
        for number, sql in MIGRATIONS:
            if number <= current:
                continue
            self.db.execute("BEGIN IMMEDIATE")
            try:
                # statement by statement: executescript() would COMMIT mid-migration
                for statement in [s.strip() for s in sql.split(";") if s.strip()]:
                    self.db.execute(statement)
                self.db.execute(f"PRAGMA user_version={number}")
                self.db.execute("COMMIT")
            except Exception:
                self.db.execute("ROLLBACK")
                raise
            current = number
        return current

    def close(self):
        self.db.close()

    # ---- writes ----------------------------------------------------------------
    def record(self, source: str, command: str, records: list[dict], received_at: float | None = None) -> bool:
        """Stores one NH-MESH reply. Returns False for a duplicate or a reply
        without a valid header (those are not observations)."""
        if type(records) is not list or not 1<=len(records)<=128 or type(records[0]) is not dict or records[0].get("t") != "hdr" or records[0].get("v") != 1:
            return False
        hdr = privacy.header(records[0])
        boot, seq = hdr.get("boot"), hdr.get("seq")
        if not privacy.match(privacy.NAME)(source) or not privacy.boot(boot) or not privacy.counter(seq):
            return False
        at = self.clock() if received_at is None else received_at
        if not privacy.real(0,2**53)(at):return False
        body, _ = privacy.records(records[1:])
        encoded=json.dumps(body,separators=(",",":"))
        if len(encoded)>65536:return False
        command = privacy.command(command)
        # One reply plus its bounded job updates is atomic. SAVEPOINT also
        # composes with the explicit offline restore transaction.
        self.db.execute("SAVEPOINT nh_reply")
        try:
            cur = self.db.execute(
                "INSERT OR IGNORE INTO observations(source,boot_id,sequence,received_at,mcu_uptime_ms,command,op,ok,code,"
                "detail,fw,profile,records) VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?)",
                (source, boot.lower(), seq, at, hdr.get("up"), command, hdr.get("op"), int(bool(hdr.get("ok"))),
                 hdr.get("code"), hdr.get("detail"), hdr.get("fw"), hdr.get("profile"), encoded))
            if cur.rowcount != 1:
                self.db.execute("RELEASE nh_reply")
                return False
            for job in (r for r in body if r.get("t") == "job" and privacy.token(r.get("job"))):
                self.db.execute(
                    "INSERT INTO jobs(source,token,boot_id,op,args,state,code,detail,records,mutation,first_seen,last_seen) "
                    "VALUES(?,?,?,?,?,?,?,?,?,?,?,?) ON CONFLICT(source,boot_id,token) DO UPDATE SET state=excluded.state,"
                    "code=excluded.code,detail=excluded.detail,records=excluded.records,last_seen=excluded.last_seen,"
                    "event_seq=CASE WHEN jobs.state IS excluded.state AND jobs.code IS excluded.code THEN jobs.event_seq ELSE jobs.event_seq+1 END,"
                    "published=CASE WHEN jobs.state IS excluded.state AND jobs.code IS excluded.code THEN jobs.published ELSE 0 END",
                    (source, job["job"].lower(), boot.lower(), job.get("op"), job.get("args"), job.get("state"), job.get("code"),
                     job.get("detail"), job.get("records"), int(bool(job.get("mut"))), at, at))
            self.db.execute("RELEASE nh_reply")
            return True
        except BaseException:
            self.db.execute("ROLLBACK TO nh_reply")
            self.db.execute("RELEASE nh_reply")
            raise


    def transport_error(self, source: str, command: str, error: str) -> None:
        self.db.execute("INSERT INTO transport_events(source,at,command,error) VALUES(?,?,?,?)",
                        (source, self.clock(), privacy.command(command), privacy.diagnostic(error)))

    def add_telemetry(self, source: str, boot_id: str, sequence: int, received_at: float, sample: dict) -> bool:
        if not privacy.match(privacy.NAME)(source) or not privacy.boot(boot_id) or not privacy.counter(sequence) or not privacy.real(0,2**53)(received_at):
            return False
        cur = self.db.execute("INSERT OR IGNORE INTO telemetry VALUES(?,?,?,?,?)",
                              (source, boot_id, sequence, received_at, json.dumps(privacy.telemetry(sample), separators=(",", ":"))))
        return cur.rowcount == 1

    def cursor(self, name: str) -> int:
        row = self.db.execute("SELECT position FROM ingest_cursor WHERE name=?", (name,)).fetchone()
        return row[0] if row else 0

    def set_cursor(self, name: str, position: int) -> None:
        self.db.execute("INSERT INTO ingest_cursor VALUES(?,?) ON CONFLICT(name) DO UPDATE SET position=excluded.position",
                        (name, position))

    # ---- reads for publishing and health ---------------------------------------
    def unpublished_observations(self, limit: int = 50) -> list[dict]:
        rows = self.db.execute(
            "SELECT id,source,boot_id,sequence,received_at,mcu_uptime_ms,command,op,ok,code,detail,fw,profile,records "
            "FROM observations WHERE published=0 ORDER BY id LIMIT ?", (limit,)).fetchall()
        return [self._obs(r) for r in rows]

    def mark_observation_published(self, row_id: int, identity=None) -> None:
        if identity is None:  # local compatibility callers
            self.db.execute("UPDATE observations SET published=1 WHERE id=?", (row_id,))
        else:
            self.db.execute("UPDATE observations SET published=1 WHERE id=? AND source=? AND boot_id=? AND sequence=?", (row_id,*identity))

    def unpublished_jobs(self, limit: int = 50) -> list[dict]:
        rows = self.db.execute(
            "SELECT source,token,boot_id,op,args,state,code,detail,records,mutation,first_seen,last_seen,event_seq FROM jobs "
            "WHERE published=0 ORDER BY last_seen LIMIT ?", (limit,)).fetchall()
        keys = ("source", "token", "boot_id", "op", "args", "state", "code", "detail", "records", "mutation",
                "first_seen", "last_seen", "event_seq")
        return [dict(zip(keys, r)) for r in rows]

    def mark_job_published(self, source: str, token: str, state: str | None, code: str | None, boot_id=None, event_seq=None) -> None:
        if boot_id is None or event_seq is None:
            # Legacy local caller: refuse an ambiguous token across boots.
            rows=self.db.execute("SELECT boot_id,event_seq FROM jobs WHERE source=? AND token=?",(source,token)).fetchall()
            if len(rows)!=1:return
            boot_id,event_seq=rows[0]
        self.db.execute("UPDATE jobs SET published=1 WHERE source=? AND token=? AND boot_id=? AND event_seq=? AND state IS ? AND code IS ?",
                        (source, token, boot_id, event_seq, state, code))

    def latest(self, source: str) -> dict:
        """Most recent caps/status/state records for a source (for retained status)."""
        out: dict = {}
        rows = self.db.execute("SELECT received_at,boot_id,records,fw,profile FROM observations WHERE source=? "
                               "AND boot_id=(SELECT boot_id FROM observations WHERE source=? ORDER BY received_at DESC,id DESC LIMIT 1) "
                               "ORDER BY received_at DESC,id DESC LIMIT 40", (source, source)).fetchall()
        for at, boot, records, fw, profile in rows:
            out.setdefault("observed_at", at)
            out.setdefault("boot_id", boot)
            if privacy.fw(fw):
                out.setdefault("fw", fw)
            if privacy.profile(profile):
                out.setdefault("profile", profile)
            for r in privacy.records(json.loads(records))[0]:
                if r.get("t") in ("caps", "status", "wifi", "zb.state", "th.state"):
                    out.setdefault(r["t"], r)
                    out.setdefault("record_times", {}).setdefault(r["t"], at)
        err = self.db.execute("SELECT at,error FROM transport_events WHERE source=? ORDER BY id DESC LIMIT 1",
                              (source,)).fetchone()
        if err:
            out["last_transport_error"] = {"at": err[0], "error": privacy.diagnostic(err[1])}
        return out

    def stats(self) -> dict:
        q = lambda sql: self.db.execute(sql).fetchone()[0]  # noqa: E731
        return {"schema": self.version(), "observations": q("SELECT COUNT(*) FROM observations"),
                "unpublished": q("SELECT COUNT(*) FROM observations WHERE published=0"),
                "jobs": q("SELECT COUNT(*) FROM jobs"), "telemetry": q("SELECT COUNT(*) FROM telemetry"),
                "transport_events": q("SELECT COUNT(*) FROM transport_events"),
                "last_observation": q("SELECT MAX(received_at) FROM observations")}

    # ---- retention, backup, export ----------------------------------------------
    def prune(self, retention_days: float, batch: int = 500) -> int:
        if type(batch) is not int or not 1<=batch<=1000:
            raise ValueError("prune batch")
        cutoff = self.clock() - retention_days * 86400
        removed = 0
        for table, column, extra in (("observations", "received_at", " AND published=1"),
                                     ("transport_events", "at", ""), ("telemetry", "received_at", ""),
                                     ("jobs", "last_seen", " AND published=1")):
            removed += self.db.execute(f"DELETE FROM {table} WHERE rowid IN (SELECT rowid FROM {table} WHERE {column} < ?{extra} ORDER BY {column},rowid LIMIT ?)", (cutoff,batch)).rowcount
        return removed

    def backup(self, dest: str | os.PathLike) -> None:
        target = sqlite3.connect(str(dest))
        try:
            self.db.backup(target)
        finally:
            target.close()

    def export(self, dest: str | os.PathLike) -> int:
        """Sanitized offline export: one JSON object per line, header first."""
        n = 0
        tmp = Path(str(dest) + ".tmp")
        with open(tmp, "w", encoding="ascii") as f:
            f.write(json.dumps({"schema": EXPORT_SCHEMA, "exported_at": self.clock(), "db_schema": self.version()}) + "\n")
            for row in self.db.execute(
                    "SELECT id,source,boot_id,sequence,received_at,mcu_uptime_ms,command,op,ok,code,detail,fw,profile,"
                    "records FROM observations ORDER BY id"):
                obs = self._obs(row)
                obs = privacy.observation(obs)
                if obs is None:
                    continue
                f.write(json.dumps({"kind": "observation", **obs}, separators=(",", ":")) + "\n")
                n += 1
            for row in self.db.execute("SELECT source,boot_id,sequence,received_at,sample FROM telemetry ORDER BY received_at"):
                f.write(json.dumps({"kind": "telemetry", "source": row[0], "boot_id": row[1], "sequence": row[2],
                                    "received_at": row[3], "sample": privacy.telemetry(json.loads(row[4]))}, separators=(",", ":")) + "\n")
                n += 1
        os.replace(tmp, dest)
        return n

    def restore(self, src: str | os.PathLike) -> tuple[int, int]:
        """Imports an export. Returns (inserted, duplicates). Existing rows win."""
        inserted = dup = 0
        with open(src, encoding="ascii") as f:
            head = json.loads(f.readline())
            if head.get("schema") != EXPORT_SCHEMA:
                raise ValueError("not a CHRONICLE export")
            self.db.execute("BEGIN IMMEDIATE")
            try:
                for line in f:
                    item = json.loads(line)
                    if item.get("kind") == "observation":
                        records = [{"v": 1, "t": "hdr", "op": item["op"], "ok": bool(item["ok"]), "code": item["code"],
                                    "detail": item["detail"], "boot": item["boot_id"], "seq": item["sequence"],
                                    "up": item["mcu_uptime_ms"], "fw": item["fw"], "profile": item["profile"]}]
                        records += item["records"]
                        ok = self.record(item["source"], item["command"], records, item["received_at"])
                        if ok:
                            self.db.execute("UPDATE observations SET published=1 WHERE source=? AND boot_id=? AND sequence=?",
                                            (item["source"], item["boot_id"], item["sequence"]))
                    elif item.get("kind") == "telemetry":
                        ok = self.add_telemetry(item["source"], item["boot_id"], item["sequence"], item["received_at"],
                                                item["sample"])
                    else:
                        continue
                    inserted += ok
                    dup += not ok
                self.db.execute("COMMIT")
            except Exception:
                self.db.execute("ROLLBACK")
                raise
        return inserted, dup

    @staticmethod
    def _obs(row) -> dict:
        keys = ("id", "source", "boot_id", "sequence", "received_at", "mcu_uptime_ms", "command", "op", "ok", "code",
                "detail", "fw", "profile", "records")
        d = dict(zip(keys, row))
        d["ok"] = bool(d["ok"])
        d["records"] = json.loads(d["records"])
        return d


def iter_export(path: str | os.PathLike) -> Iterator[dict]:
    with open(path, encoding="ascii") as f:
        for line in f:
            yield json.loads(line)


__all__: Iterable[str] = ["Chronicle", "sanitize", "iter_export", "EXPORT_SCHEMA"]
