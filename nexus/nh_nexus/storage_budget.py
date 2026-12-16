"""Opt-in transactional outbox maintenance for NH-FABRIC-04.
No existing history is modified unless the operator enables this policy.
Bounded batches; exact counts, not assertions of contiguous sequence ranges.
"""
import sqlite3
import time
from pathlib import Path
import shutil
import threading

DDL="""
CREATE TABLE IF NOT EXISTS outbox_gaps(
 id INTEGER PRIMARY KEY, table_name TEXT NOT NULL, source TEXT NOT NULL,
 boot_id TEXT NOT NULL, kind TEXT NOT NULL, seq_from INTEGER, seq_to INTEGER,
 n INTEGER NOT NULL, at REAL NOT NULL);
CREATE TABLE IF NOT EXISTS outbox_gap_totals(
 table_name TEXT NOT NULL, kind TEXT NOT NULL, n INTEGER NOT NULL,
 PRIMARY KEY(table_name,kind));
CREATE TABLE IF NOT EXISTS storage_pauses(
 worker TEXT PRIMARY KEY, started REAL, episodes INTEGER NOT NULL DEFAULT 0,
 seconds REAL NOT NULL DEFAULT 0);
"""

class Budget:
    def __init__(self,cfg):
        self.enabled=cfg.get("enabled",False)
        if type(self.enabled) is not bool:
            raise ValueError("storage.enabled must be boolean")
        self.observations=self._limit(cfg,"max_observations",100000,1,1000000)
        self.jobs=self._limit(cfg,"max_jobs",10000,1,100000)
        self.age=self._limit(cfg,"max_age_days",14,1,365)
        self.gaps=self._limit(cfg,"max_gap_rows",10000,1,100000)
        self.min_free=self._limit(cfg,"min_free_mib",1024,1,1048576)*1048576
        self.max_bytes=self._limit(cfg,"max_db_mib",512,1,1048576)*1048576
        self.telemetry=self._limit(cfg,"max_telemetry",100000,1,1000000)
        self.events=self._limit(cfg,"max_transport_events",10000,1,1000000)
        self.published_obs=self._limit(cfg,"max_published_observations",100000,1,1000000)
        self.published_jobs=self._limit(cfg,"max_published_jobs",10000,1,1000000)
        self._lock=threading.Lock()
        self._wal_peak=0

    @staticmethod
    def _limit(cfg,k,default,lo,hi):
        v=cfg.get(k,default)
        if type(v) is not int or not lo<=v<=hi:
            raise ValueError("invalid storage limit "+k)
        return v

    def space(self,path):
        p=Path(path)
        # Both NEXUS databases are covered, including transient WAL/SHM files.
        def size(q):
            try:return q.stat().st_size
            except FileNotFoundError:return 0
        roots={p,p.with_name("device-health.sqlite")}
        wal=sum(size(Path(str(q)+"-wal")) for q in roots)
        total=wal+sum(size(q)+size(Path(str(q)+"-shm")) for q in roots)
        with self._lock:
            self._wal_peak=max(self._wal_peak,wal)
            peak=self._wal_peak
        return {"bytes":total,"wal_bytes":wal,"wal_sampled_peak_bytes":peak,
                "free_bytes":shutil.disk_usage(p.parent).free,
                "budget_bytes":self.max_bytes,"min_free_bytes":self.min_free}

    def initialize(self,db):
        db.executescript(DDL)
        db.execute("PRAGMA journal_size_limit=16777216")

    def enforce(self,db,now=None,batch=500):
        if not self.enabled:return 0
        if not 1<=batch<=1000:raise ValueError("batch")
        now=time.time() if now is None else now
        cutoff=now-self.age*86400
        removed=0
        db.execute("BEGIN IMMEDIATE")
        try:
            for table,age_col,cap,seq in (("observations","received_at",self.observations,"sequence"),
                                          ("jobs","last_seen",self.jobs,"NULL")):
                for kind in ("dropped_age","dropped_cap"):
                    where="published=0"
                    params=[]
                    limit=batch
                    if kind=="dropped_age":
                        where+=" AND "+age_col+"<?"
                        params.append(cutoff)
                    else:
                        over=db.execute("SELECT COUNT(*) FROM "+table+" WHERE published=0").fetchone()[0]-cap
                        limit=min(batch,max(0,over))
                    if not limit:continue
                    rows=db.execute(f"SELECT rowid,source,boot_id,{seq} FROM {table} WHERE {where} ORDER BY {age_col},rowid LIMIT ?",(*params,limit)).fetchall()
                    groups={}
                    for rid,source,boot,s in rows:
                        groups.setdefault((source,boot),[]).append(s)
                    for (source,boot),values in groups.items():
                        a,b=(min(values),max(values)) if values[0] is not None else (None,None)
                        db.execute("INSERT INTO outbox_gaps(table_name,source,boot_id,kind,seq_from,seq_to,n,at) VALUES(?,?,?,?,?,?,?,?)",(table,source,boot,kind,a,b,len(values),now))
                    if rows:
                        db.executemany(f"DELETE FROM {table} WHERE rowid=? AND published=0",((x[0],) for x in rows))
                        db.execute("INSERT INTO outbox_gap_totals VALUES(?,?,?) ON CONFLICT(table_name,kind) DO UPDATE SET n=n+excluded.n",(table,kind,len(rows)))
                        removed+=len(rows)
            # Published rows and non-outbox tables have independent ceilings.
            # One bounded batch per class per maintenance tick.
            for table,age_col,where,cap in (
                ("observations","received_at","published=1",self.published_obs),
                ("jobs","last_seen","published=1",self.published_jobs),
                ("telemetry","received_at","1=1",self.telemetry),
                ("transport_events","at","1=1",self.events),
            ):
                over=db.execute(f"SELECT COUNT(*) FROM {table} WHERE {where}").fetchone()[0]-cap
                if over>0:
                    n=db.execute(f"DELETE FROM {table} WHERE rowid IN (SELECT rowid FROM {table} WHERE {where} ORDER BY {age_col},rowid LIMIT ?)",(min(batch,over),)).rowcount
                    db.execute("INSERT INTO outbox_gap_totals VALUES(?,?,?) ON CONFLICT(table_name,kind) DO UPDATE SET n=n+excluded.n",(table,"history_cap",n))
                    removed+=n
            over=db.execute("SELECT COUNT(*) FROM outbox_gaps").fetchone()[0]-self.gaps
            if over>0:
                db.execute("DELETE FROM outbox_gaps WHERE id IN (SELECT id FROM outbox_gaps ORDER BY id LIMIT ?)",(min(batch,over),))
            db.execute("COMMIT")
        except BaseException:
            if db.in_transaction:db.execute("ROLLBACK")
            raise
        return removed

    def checkpoint(self,db,path):
        """Measure WAL and reclaim it under pressure if readers permit.
        TRUNCATE is bounded by a short busy timeout. A pinned reader is
        not killed, and inability to truncate is not success.
        """
        before=self.space(path)
        passive=db.execute("PRAGMA wal_checkpoint(PASSIVE)").fetchone()
        if before["bytes"]>=self.max_bytes or before["free_bytes"]<self.min_free:
            old=db.execute("PRAGMA busy_timeout").fetchone()[0]
            try:
                db.execute("PRAGMA busy_timeout=50")
                db.execute("PRAGMA wal_checkpoint(TRUNCATE)").fetchone()
            finally:
                db.execute(f"PRAGMA busy_timeout={old}")
        self.space(path)
        return passive

    def pressure(self,db,path):
        result=self.space(path)
        reasons=[]
        if result["bytes"]>=self.max_bytes:reasons.append("bytes")
        if result["free_bytes"]<self.min_free:reasons.append("free_space")
        # Soft row ceilings: one in-flight observation/import may overshoot.
        # Stop admission while bounded maintenance catches up.
        for table,where,cap in (
            ("observations","published=0",self.observations),
            ("jobs","published=0",self.jobs),
            ("observations","published=1",self.published_obs),
            ("jobs","published=1",self.published_jobs),
            ("telemetry","1=1",self.telemetry),
            ("transport_events","1=1",self.events),
            ("outbox_gaps","1=1",self.gaps),
        ):
            if db.execute(f"SELECT COUNT(*) FROM {table} WHERE {where}").fetchone()[0]>cap:
                reasons.append(table+":"+where)
        result["reasons"]=reasons
        result["over_budget"]=bool(reasons)
        return result

    def admit(self,db,path,worker,now=None):
        """Persist only transitions. Paused duration is not a count of lost records.
        If the disk cannot write the ledger, fail closed and let the supervisor
        report the SQLite failure rather than pretend the gap was recorded.
        """
        if not self.enabled:return True
        now=time.time() if now is None else now
        blocked=self.pressure(db,path)["over_budget"]
        row=db.execute("SELECT started FROM storage_pauses WHERE worker=?",(worker,)).fetchone()
        if blocked and (not row or row[0] is None):
            db.execute("INSERT INTO storage_pauses(worker,started,episodes) VALUES(?,?,1) ON CONFLICT(worker) DO UPDATE SET started=excluded.started,episodes=episodes+1",(worker,now))
        elif not blocked and row and row[0] is not None:
            db.execute("UPDATE storage_pauses SET seconds=seconds+MAX(0,?-started),started=NULL WHERE worker=?",(now,worker))
        return not blocked

    def status(self,db,path):
        result=self.pressure(db,path)
        result["dropped"]={a+":"+b:n for a,b,n in db.execute("SELECT table_name,kind,n FROM outbox_gap_totals")}
        now=time.time()
        result["pauses"]={w:{"active":s is not None,"episodes":n,
                              "seconds":round(t+(max(0,now-s) if s is not None else 0),1)}
                          for w,s,n,t in db.execute("SELECT worker,started,episodes,seconds FROM storage_pauses")}
        return result
