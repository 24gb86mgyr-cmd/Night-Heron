"""Single-flight, bounded, on-demand 4C2 cache. No periodic refresh.
Only the worker touches the upstream Weather object's mutable cache.
"""
from collections import OrderedDict
import re
import threading
import time

class Pending(Exception):
    pass

class WeatherWorker:
    def __init__(self,weather,*,clock=time.monotonic,limit=16):
        self.weather=weather
        self.clock=clock
        self.limit=limit
        self.lock=threading.Lock()
        self.rows=OrderedDict()
        self.active=None
        self.last_start=float("-inf")
        self.failed_at=float("-inf")

    @staticmethod
    def key(query):
        # Match the existing route; validate before starting a worker.
        if set(query)-{"zip","lat","lon","units"} or any(len(v)!=1 for v in query.values()):
            raise ValueError("invalid query")
        unit=query.get("units",["F"])[0]
        if unit not in ("C","F"):
            raise ValueError("units")
        if "zip" in query and not ({"lat","lon"}&set(query)):
            z=query["zip"][0]
            if not re.fullmatch(r"[0-9]{5}",z):
                raise ValueError("ZIP")
            return ("zip",z,unit)
        if "zip" not in query and {"lat","lon"}<=set(query):
            from .fourcast import coord
            a,b=coord(query["lat"][0],query["lon"][0])
            return ("gps",a,b,unit)
        raise ValueError("location")

    @staticmethod
    def age(record,elapsed):
        # Age cached record and alerts independently. Never label expired
        # cached alerts as current; beyond 15 min remove their details.
        lines=record.splitlines()
        m=re.search(r" A=([0-9]+) ",lines[0])
        if not m:
            raise ValueError("missing forecast age")
        a=int(m[1])+elapsed
        if a>10800:
            raise ValueError("forecast expired")
        lines[0]=lines[0][:m.start(1)]+str(a)+lines[0][m.end(1):]
        if a>=1800:
            lines[0]=lines[0].replace(" S=FRESH"," S=STALE")
        for i,line in enumerate(lines):
            if line.startswith(("Q OK|","Q STALE|")):
                state,n,age=line[2:].split("|")
                age=int(age)+elapsed
                if age>900:
                    lines[i]="Q UNKNOWN|-1|-1"
                    lines=[s for s in lines if not s.startswith("W ")]
                else:
                    lines[i]=f"Q {'STALE' if state=='STALE' or age>=300 else 'OK'}|{n}|{age}"
                break
        result="\n".join(lines)+"\n"
        if len(result.encode("ascii"))>1024:
            raise ValueError("record exceeds budget")
        return result

    def _fetch(self,key,query):
        result=None
        try:
            result=self.weather.query(query)
            self.age(result,0)
        except Exception:
            result=None
        finally:
            with self.lock:
                if result is not None:
                    self.rows[key]=(self.clock(),result)
                    self.rows.move_to_end(key)
                    while len(self.rows)>self.limit:
                        self.rows.popitem(last=False)
                else:
                    self.failed_at=self.clock()
                self.active=None

    def query(self,query):
        key=self.key(query)
        now=self.clock()
        with self.lock:
            cached=self.rows.get(key)
            if cached:
                self.rows.move_to_end(key)
                elapsed=max(0,int(now-cached[0]))
                try:
                    record=self.age(cached[1],elapsed)
                except ValueError:
                    record=None
                # Revalidate on demand at the shortest alert TTL.
                if record is not None and elapsed<60:
                    return record
            else:
                record=None
            if self.active is None and now-self.last_start>=1 and now-self.failed_at>=5:
                self.active=key
                self.last_start=now
                threading.Thread(target=self._fetch,args=(key,{k:list(v) for k,v in query.items()}),daemon=True).start()
            if record is not None:
                return record
        raise Pending()
