"""NH-CORE-03 / 4CAST: independent, on-demand NWS gateway.

No background refresh, no third-party geocoding, no request logging.
4C2 is a new bounded protocol; not compatible with the unshipped 4C1 sketch.
"""
from __future__ import annotations

import argparse
import csv
import ipaddress
import json
import math
import re
import time
import threading
import tomllib
import urllib.request
from collections import OrderedDict
from datetime import datetime
from http.server import BaseHTTPRequestHandler, HTTPServer
from urllib.parse import parse_qs, urlencode, urlsplit

ORIGIN = "https://api.weather.gov"
MAX_RECORD = 1024
MAX_JSON = 4 * 1024 * 1024
FETCH_TIMEOUT_S = 8
FETCH_READ_BUDGET_S = 12
ZIP = re.compile(r"[0-9]{5}\Z")
GRID = re.compile(r"[A-Z]{3}\Z")


def coord(lat, lon):
    lat, lon = float(lat), float(lon)
    if not (math.isfinite(lat) and math.isfinite(lon) and -90 <= lat <= 90 and -180 <= lon <= 180):
        raise ValueError("invalid coordinates")
    return round(lat, 2), round(lon, 2)


def load_zcta(path):
    """Census ZCTA Gazetteer: 2020 national files are tab-delimited, later years are
    pipe-delimited; the delimiter is taken from the header row, which must name GEOID,
    INTPTLAT and INTPTLONG."""
    out = {}
    with open(path, encoding="utf-8-sig", newline="") as f:
        header = f.readline()
        delim = "|" if header.count("|") > header.count("\t") else "\t"
        names = {h.strip() for h in header.split(delim)}
        if not {"GEOID", "INTPTLAT", "INTPTLONG"} <= names:
            raise ValueError("not a Census ZCTA Gazetteer file (GEOID, INTPTLAT, INTPTLONG)")
        f.seek(0)
        for row in csv.DictReader(f, delimiter=delim):
            row = {k.strip(): v.strip() for k, v in row.items() if k is not None and v is not None}
            z = row["GEOID"]
            if ZIP.fullmatch(z):
                out[z] = coord(row["INTPTLAT"], row["INTPTLONG"])
    return out


def nws_url(url):
    u = urlsplit(url)
    if u.scheme != "https" or u.netloc != "api.weather.gov" or u.fragment:
        raise ValueError("unexpected upstream origin")
    return url


class Redirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        return super().redirect_request(req, fp, code, msg, headers, nws_url(newurl))


class Fetcher:
    def __init__(self, contact):
        if not isinstance(contact, str) or not contact.strip() or len(contact) > 160 or any(ord(c)<32 or ord(c)>126 for c in contact):
            raise ValueError("set a real printable NWS contact in fourcast.toml")
        self.ua = "NightHeron-NEXUS/0.3 (" + contact.strip() + ")"
        self.opener = urllib.request.build_opener(Redirect())

    def __call__(self, url):
        req = urllib.request.Request(nws_url(url), headers={"User-Agent": self.ua, "Accept": "application/geo+json"})
        # A socket timeout alone does not bound a slow-drip response.
        # Check monotonic elapsed time between bounded reads. DNS and a
        # currently blocked socket read can still extend this soft deadline;
        # the single worker isolates those delays from HTTP handlers.
        deadline=time.monotonic()+FETCH_READ_BUDGET_S
        raw=bytearray()
        with self.opener.open(req, timeout=FETCH_TIMEOUT_S) as r:
            while True:
                if time.monotonic()>=deadline:
                    raise TimeoutError("upstream read budget exceeded")
                block=r.read1(min(65536,MAX_JSON+1-len(raw)))
                if not block:break
                raw.extend(block)
                if len(raw)>MAX_JSON:
                    raise ValueError("upstream response exceeds budget")
        data = json.loads(raw)
        if not isinstance(data, dict):
            raise ValueError("upstream response is not an object")
        return data


class Cache:
    def __init__(self, clock=time.time, limit=32):
        self.clock, self.limit = clock, limit
        self.rows = OrderedDict()

    def get(self, key, ttl, max_age, loader):
        now = self.clock()
        old = self.rows.get(key)
        if old:
            self.rows.move_to_end(key)
            age = now-old[0]
            if 0 <= age < ttl:
                return old[1], old[0], False
        try:
            value = loader()
        except (OSError, ValueError, KeyError, TypeError):
            if old and 0 <= now-old[0] <= max_age:
                return old[1], old[0], True
            raise
        fetched = self.clock()
        self.rows[key] = (fetched, value)
        self.rows.move_to_end(key)
        while len(self.rows)>self.limit:
            self.rows.popitem(last=False)
        return value, fetched, False


def clean(value, n, token=False):
    s = "".join(c if 32<=ord(c)<127 and c not in "|=" else " " for c in str(value or ""))
    s = " ".join(s.split())
    return (s.replace(" ", "_") if token else s)[:n]


def number(v, low, high):
    if type(v) not in (int,float) or not math.isfinite(v) or not low<=v<=high:
        raise ValueError("invalid weather value")
    return v


def temperature(p, units):
    v = number(p["temperature"], -160, 160)
    src = p.get("temperatureUnit")
    if src not in ("F", "C") or units not in ("F", "C"):
        raise ValueError("invalid temperature unit")
    if src != units:
        v = (v-32)*5/9 if units=="C" else v*9/5+32
    return round(v)


def pop(p):
    v = (p.get("probabilityOfPrecipitation") or {}).get("value")
    return -1 if v is None else round(number(v,0,100))


def periods(data):
    rows = data["properties"]["periods"]
    if not isinstance(rows,list) or not rows:
        raise ValueError("empty forecast")
    return rows


def build_record(label, point, forecast, hourly, alerts, age, alert_age, stale=False, units="F"):
    """N is near-term FORECAST, not a measured observation.
    Q carries alert freshness and total count, even if only 3 W rows fit.
    -1 is unknown precipitation; blank low is unavailable, not zero.
    """
    if units not in ("F","C"):
        raise ValueError("invalid units")
    p = point["properties"]
    office = p["gridId"]
    if not isinstance(office,str) or not GRID.fullmatch(office):
        raise ValueError("invalid NWS office")
    x, y = p["gridX"], p["gridY"]
    if type(x) is not int or type(y) is not int or not (0<=x<=9999 and 0<=y<=9999):
        raise ValueError("invalid NWS grid")
    loc = p.get("relativeLocation",{}).get("properties",{})
    place = clean(loc.get("city"),14,True)+","+clean(loc.get("state"),2,True)
    lines = [f"4C2 Z={clean(label,10,True)} G={office}/{x},{y} L={place} A={max(0,int(age))} U={units} S={'STALE' if stale else 'FRESH'}"]
    h = periods(hourly)
    n = h[0]
    lines.append(f"N {temperature(n,units)}|{clean(n.get('windDirection'),3)} {clean(n.get('windSpeed'),9)}|{clean(n.get('shortForecast'),24)}")
    for per in h[1:13]:
        stamp = datetime.fromisoformat(per["startTime"])
        lines.append(f"H {stamp.hour:02d}|{temperature(per,units)}|{pop(per)}|{clean(per.get('windDirection'),3)}")
    d = periods(forecast)
    count = 0
    for i, per in enumerate(d):
        if not per.get("isDaytime", False) or count>=7:
            continue
        low = temperature(d[i+1],units) if i+1<len(d) and not d[i+1].get("isDaytime",True) else ""
        lines.append(f"D {clean(per.get('name'),3)}|{temperature(per,units)}|{low}|{pop(per)}|{clean(per.get('shortForecast'),18)}")
        count += 1
    if alerts is None:
        lines.append("Q UNKNOWN|-1|-1")
    else:
        features=alerts["features"]
        if not isinstance(features,list):
            raise ValueError("invalid alerts")
        lines.append(f"Q {'STALE' if alert_age>=300 else 'OK'}|{len(features)}|{max(0,int(alert_age))}")
        for a in features[:3]:
            props=a["properties"]
            until=clean(props.get("ends") or props.get("expires"),25)
            lines.append(f"W {clean(props.get('event'),26)}|{until}")
    lines.append("E")
    out="\n".join(lines)+"\n"
    while len(out.encode("ascii"))>MAX_RECORD:
        removable=[i for i,l in enumerate(lines) if l.startswith("H ")] or [i for i,l in enumerate(lines) if l.startswith("D ")]
        if not removable:
            raise ValueError("record exceeds budget")
        lines.pop(removable[-1])
        out="\n".join(lines)+"\n"
    return out


class BadQuery(ValueError):
    """The request itself can never succeed (unknown ZIP, malformed query): answered with
    HTTP 400 so the ADV stops at once instead of retrying a 503 for 45 seconds."""


class Weather:
    def __init__(self, zcta, fetch, clock=time.time):
        self.zcta, self.fetch, self.clock = zcta, fetch, clock
        self.cache=Cache(clock)

    def resolve(self, query):
        if set(query)-{"zip","lat","lon","units"} or any(len(v)!=1 for v in query.values()):
            raise BadQuery("invalid query")
        units=query.get("units",["F"])[0]
        if units not in ("C","F"):
            raise BadQuery("invalid units")
        try:
            if "zip" in query and not ({"lat","lon"} & set(query)):
                label=query["zip"][0]
                if not ZIP.fullmatch(label) or label not in self.zcta:
                    raise BadQuery("ZIP not present in local ZCTA table")
                lat,lon=self.zcta[label]
            elif "zip" not in query and {"lat","lon"} <= set(query):
                lat,lon=coord(query["lat"][0],query["lon"][0])
                label="GPS"
            else:
                raise BadQuery("choose ZIP or coordinates")
            lat,lon=coord(lat,lon)
        except BadQuery:
            raise
        except ValueError as exc:
            raise BadQuery("invalid coordinates") from exc
        return label,units,lat,lon

    def query(self, query):
        label,units,lat,lon=self.resolve(query)
        pt=f"{lat:.2f},{lon:.2f}"
        point,_,p_stale=self.cache.get(("p",pt),86400,7*86400,lambda:self.fetch(ORIGIN+"/points/"+pt))
        p=point["properties"]
        office,x,y=p["gridId"],p["gridX"],p["gridY"]
        if not isinstance(office,str) or not GRID.fullmatch(office) or type(x) is not int or type(y) is not int or not(0<=x<=9999 and 0<=y<=9999):
            raise ValueError("invalid grid")
        grid=f"{ORIGIN}/gridpoints/{office}/{x},{y}/forecast"
        fc,t1,s1=self.cache.get(("f",grid),1800,10800,lambda:self.fetch(grid))
        hr,t2,s2=self.cache.get(("h",grid),1800,10800,lambda:self.fetch(grid+"/hourly"))
        try:
            al,t3,_=self.cache.get(("a",pt),300,900,lambda:self.fetch(ORIGIN+"/alerts/active?"+urlencode({"point":pt})))
            # Malformed provider data is unknown, not an empty alert list.
            if not isinstance(al.get("features"),list):
                raise ValueError("invalid alerts")
        except (OSError,ValueError,KeyError,TypeError):
            al,t3=None,self.clock()
        now=self.clock()
        return build_record(label,point,fc,hr,al,now-min(t1,t2),now-t3,p_stale or s1 or s2,units)


class Pending(Exception):
    pass


class AsyncWeather:
    """One deduplicated on-demand fetch, no queue and no periodic refresh.

    HTTP handlers only read a bounded cache or schedule work. The worker alone
    accesses Weather's upstream cache. Age is advanced when serving a record.
    """
    def __init__(self, weather, *, clock=time.monotonic, limit=16):
        if type(limit) is not int or not 1<=limit<=32:
            raise ValueError("compact cache entry limit")
        self.weather,self.clock,self.limit=weather,clock,limit
        self.lock=threading.Lock()
        self.rows=OrderedDict()
        self.inflight=None
        self.last_start=float("-inf")
        self.fail_until=0.0

    @staticmethod
    def aged(record,elapsed):
        lines=record.splitlines()
        h=lines[0].split(" ")
        age=int(h[4][2:])+int(elapsed)
        if age>10800:return None
        h[4]="A="+str(age)
        if age>=1800:h[6]="S=STALE"
        lines[0]=" ".join(h)
        for i,line in enumerate(lines):
            if line.startswith("Q "):
                status,count,age_str=line[2:].split("|")
                if status!="UNKNOWN":
                    alert_age=int(age_str)+int(elapsed)
                    if alert_age>900:
                        lines[i]="Q UNKNOWN|-1|-1"
                        lines=[x for x in lines if not x.startswith("W ")]
                    else:
                        lines[i]="Q "+("STALE" if alert_age>=300 else status)+"|"+count+"|"+str(alert_age)
                break
        out="\n".join(lines)+"\n"
        return out if len(out.encode("ascii"))<=MAX_RECORD else None

    def _fetch(self,key,q):
        try:
            record=self.weather.query(q)
            if not record.startswith("4C2 ") or not record.endswith("\nE\n") or len(record.encode("ascii"))>MAX_RECORD or self.aged(record,0) is None:
                raise ValueError("invalid compact forecast")
            with self.lock:
                self.rows[key]=(self.clock(),record)
                self.rows.move_to_end(key)
                while len(self.rows)>self.limit:self.rows.popitem(last=False)
        except Exception:
            # No upstream exception text or query location is logged.
            with self.lock:self.fail_until=self.clock()+10
        finally:
            with self.lock:self.inflight=None

    def query(self,q):
        key=self.weather.resolve(q)
        with self.lock:
            now=self.clock()
            old=self.rows.get(key)
            cached=None
            if old:
                self.rows.move_to_end(key)
                elapsed=max(0,now-old[0])
                try:cached=self.aged(old[1],elapsed)
                except (IndexError,ValueError,UnicodeError):cached=None
                if cached and elapsed<300:return cached
                if cached is None:self.rows.pop(key,None)
            if self.inflight is None and now>=self.fail_until and now-self.last_start>=1:
                self.inflight=key
                self.last_start=now
                # Copy the small validated query; no queue of pending locations.
                try:
                    threading.Thread(target=self._fetch,args=(key,{k:list(v) for k,v in q.items()}),daemon=True,name="4cast-fetch").start()
                except RuntimeError:
                    self.inflight=None
                    self.fail_until=now+10
            if cached:return cached
        raise Pending()


def make_server(bind, port, clients, weather, health_port=None):
    ip=ipaddress.ip_address(bind)
    if ip.is_unspecified or not (ip.is_loopback or ip.is_private):
        raise ValueError("4CAST requires loopback or explicitly restricted private LAN")
    allowed={ipaddress.ip_address(x) for x in clients}
    if not ip.is_loopback and not allowed:
        raise ValueError("private LAN requires explicit client IP allowlist")
    if health_port is not None and (type(health_port) is not int or not 1<=health_port<=65535):
        raise ValueError("invalid loopback handoff port")
    class Handler(BaseHTTPRequestHandler):
        server_version="NEXUS"
        sys_version=""
        def do_POST(self):
            from .health_handoff import signed_request,reply,forward
            from .ingest_health import Reject
            peer=ipaddress.ip_address(self.client_address[0])
            if not peer.is_loopback and peer not in allowed:
                reply(self,403);return
            if self.path!="/v1/health" or health_port is None:
                reply(self,404);return
            if time.monotonic()-self.server.last_health<1:
                reply(self,429);return
            self.server.last_health=time.monotonic()
            try:
                headers,body=signed_request(self)
                status=forward(headers,body,health_port)
            except Reject as exc:status=exc.status
            reply(self,status)
        def log_message(self,*args):
            pass  # do not persist ZIP or coordinates
        def do_GET(self):
            peer=ipaddress.ip_address(self.client_address[0])
            if not peer.is_loopback and peer not in allowed:
                self.reply(403,"ERR FORBIDDEN\n")
                return
            if self.headers.get_all("Transfer-Encoding") or self.headers.get_all("Content-Length") not in (None,["0"]):
                self.reply(400,"ERR BODY NOT ALLOWED\n")
                return
            url=urlsplit(self.path)
            if url.path!="/v1/4cast" or len(self.path)>160:
                self.reply(404,"ERR NOT FOUND\n")
                return
            try:
                q=parse_qs(url.query,strict_parsing=True,keep_blank_values=True,max_num_fields=3)
            except ValueError:
                self.reply(400,"ERR BAD QUERY\n")
                return
            try:
                if time.monotonic()-self.server.last_request<1:
                    self.reply(429,"ERR RETRY\n")
                    return
                self.server.last_request=time.monotonic()
                record=weather.query(q)
            except Pending:
                self.reply(503,"ERR FORECAST PENDING\n")
                return
            except BadQuery:
                self.reply(400,"ERR UNKNOWN LOCATION\n")
                return
            except (OSError,ValueError,KeyError,TypeError,OverflowError):
                self.reply(503,"ERR FORECAST UNAVAILABLE\n")
                return
            self.reply(200,record)
        def reply(self,code,body):
            payload=body.encode("ascii")
            self.send_response(code)
            self.send_header("Content-Type","text/plain; charset=us-ascii")
            self.send_header("Content-Length",str(len(payload)))
            self.send_header("Cache-Control","no-store")
            if code in (429,503):self.send_header("Retry-After","3")
            self.end_headers()
            try:
                self.wfile.write(payload)
            except OSError:
                pass
    class Server(HTTPServer):
        address_family=__import__("socket").AF_INET6 if ip.version==6 else __import__("socket").AF_INET
        last_request=float("-inf")
        last_health=float("-inf")
        def get_request(self):
            sock,addr=super().get_request()
            sock.settimeout(3)
            return sock,addr
    return Server((bind,int(port)),Handler)


def configured_weather(cfg):
    """All executable gateway configurations use bounded asynchronous fetch.
    The old async_cache setting is tolerated for migration, never a bypass.
    """
    zcta=load_zcta(cfg["zcta_file"]) if cfg.get("zcta_file") else {}
    return AsyncWeather(Weather(zcta,Fetcher(cfg["contact"])))

def main(argv=None):
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--config",default="/etc/night-heron/fourcast.toml")
    a=p.parse_args(argv)
    with open(a.config,"rb") as f:
        cfg=tomllib.load(f)["fourcast"]
    weather=configured_weather(cfg)
    with make_server(cfg.get("bind","127.0.0.1"),cfg.get("port",8788),cfg.get("allowed_clients",[]),weather,cfg.get("health_core_port")) as server:
        try:
            server.serve_forever()
        except KeyboardInterrupt:
            pass


if __name__=="__main__":
    main()
