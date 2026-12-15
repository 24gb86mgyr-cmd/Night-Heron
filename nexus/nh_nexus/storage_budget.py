"""Opt-in transactional outbox maintenance for NH-FABRIC-04.
No existing history is modified unless the operator enables this policy.
Bounded batches; exact counts, not assertions of contiguous sequence ranges.
"""
import sqlite3
import time
from pathlib import Path
import shutil

DDL="""
CREATE TABLE IF NOT EXISTS outbox_gaps(
 id INTEGER PRIMARY KEY, table_name TEXT NOT NULL, source TEXT NOT NULL,
 boot_id TEXT NOT NULL, kind TEXT NOT NULL, seq_from INTEGER, seq_to INTEGER,
 n INTEGER NOT NULL, at REAL NOT NULL);
CREATE TABLE IF NOT EXISTS outbox_gap_totals(
 table_name TEXT NOT NULL, kind TEXT NOT NULL, n INTEGER NOT NULL,
 PRIMARY KEY(table_name,kind));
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

    @staticmethod
    def _limit(cfg,k,default,lo,hi):
        v=cfg.get(k,default)
        if type(v) is not int or not lo<=v<=hi:
            raise ValueError("invalid storage limit "+k)
        return v

    def space(self,path):
        p=Path(path)
        size=sum(q.stat().st_size for q in (p,Path(str(p)+"-wal"),Path(str(p)+"-shm")) if q.exists())
        return {"bytes":size,"free_bytes":shutil.disk_usage(p.parent).free,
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
            db.execute("DELETE FROM outbox_gaps WHERE id IN (SELECT id FROM outbox_gaps ORDER BY id DESC LIMIT -1 OFFSET ?)",(self.gaps,))
            db.execute("COMMIT")
        except BaseException:
            if db.in_transaction:db.execute("ROLLBACK")
            raise
        return removed

    def status(self,db,path):
        result=self.space(path)
        result["over_budget"]=result["bytes"]>=self.max_bytes or result["free_bytes"]<self.min_free
        result["dropped"]={a+":"+b:n for a,b,n in db.execute("SELECT table_name,kind,n FROM outbox_gap_totals")}
        return result
