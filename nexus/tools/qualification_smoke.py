"""Disposable real-process smoke. No production endpoints or hardware.
Requires Mosquitto, Paho, root-managed nightheron group and synchronized time.
The test contact is the public project contact supplied by the runner.
"""
import contextlib
import hashlib
import hmac
import json
import os
import secrets
import socket
import sqlite3
import subprocess
import sys
import tempfile
import threading
import time
import urllib.error
import urllib.request
from pathlib import Path

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT))
from nh_nexus.chronicle import Chronicle
from nh_nexus.doctor import synchronized
from nh_nexus.ingest_health import canonical
from nh_nexus.publisher import Publisher,make_paho_client,T_SENTINEL_STATUS
from nh_nexus.storage_budget import Budget

def port():
    with socket.socket() as s:
        s.bind(("127.0.0.1",0))
        return s.getsockname()[1]

def wait_port(p,proc):
    until=time.monotonic()+15
    while time.monotonic()<until:
        if proc.poll() is not None:raise RuntimeError("service exited")
        try:
            with socket.create_connection(("127.0.0.1",p),timeout=.2):return
        except OSError:time.sleep(.1)
    raise RuntimeError("service did not listen")

def start(stack,argv,**kw):
    p=subprocess.Popen(argv,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL,**kw)
    def stop():
        if p.poll() is None:
            p.terminate()
            try:p.wait(15)
            except subprocess.TimeoutExpired:p.kill();p.wait()
    stack.callback(stop)
    return p

def http(url,body=None,headers=None):
    req=urllib.request.Request(url,data=body,headers=headers or {})
    try:
        with urllib.request.urlopen(req,timeout=8) as r:
            return r.status,r.read(),dict(r.headers)
    except urllib.error.HTTPError as e:
        return e.code,e.read(),dict(e.headers)

def require(condition,label):
    if not condition:raise AssertionError(label)
    print("PASS",label,flush=True)

def smoke():
    synced=synchronized()
    print("Actual clock synchronization:",synced,flush=True)
    contact=os.environ.get("NH_NWS_CONTACT","").strip()
    if not contact:raise RuntimeError("real NWS application contact required")
    with tempfile.TemporaryDirectory() as tmp,contextlib.ExitStack() as stack:
        d=Path(tmp)
        broker_port,core_port,gw_port=port(),port(),port()
        while len({broker_port,core_port,gw_port})!=3:
            broker_port,core_port,gw_port=port(),port(),port()
        # Hold a non-listening socket so the proxy endpoint cannot be reused.
        proxy=stack.enter_context(socket.socket())
        proxy.bind(("127.0.0.1",0))
        dead=proxy.getsockname()[1]
        pw=d/"passwd"
        fabric_pw,reader_pw=secrets.token_hex(24),secrets.token_hex(24)
        for user,password in (("nexus-fabric",fabric_pw),("neon-reader",reader_pw)):
            subprocess.run(["mosquitto_passwd","-b"]+(["-c"] if not pw.exists() else [])+[str(pw),user,password],check=True,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
        acl=d/"acl"
        acl.write_bytes((ROOT/"mosquitto/night-heron.acl.example").read_bytes())
        conf=d/"mosquitto.conf"
        conf.write_text(f"listener {broker_port} 127.0.0.1\nallow_anonymous false\npassword_file {pw}\nacl_file {acl}\n")
        broker=start(stack,["mosquitto","-c",str(conf)])
        wait_port(broker_port,broker)
        for name,password in (("fabric",fabric_pw),("reader",reader_pw)):
            f=d/(name+".pass")
            f.write_text(password+"\n");f.chmod(0o600)
        # Exercise the production permission gate using disposable files only.
        subprocess.run(["sudo","chown","root:nightheron",str(d/"fabric.pass")],check=True)
        subprocess.run(["sudo","chmod","0640",str(d/"fabric.pass")],check=True)
        key=secrets.token_bytes(32)
        keyfile=d/"health.key"
        raw=d/"health.tmp"
        raw.write_text(key.hex()+"\n");raw.chmod(0o600)
        subprocess.run(["sudo","install","-m","0640","-o","root","-g","nightheron",str(raw),str(keyfile)],check=True)
        raw.unlink()
        state=d/"state"
        cfg=d/"nexus.toml"
        cfg.write_text(f'[nexus]\nstate_dir = {json.dumps(str(state))}\nretention_days = 90\n[health]\nbind = "127.0.0.1"\nport = {core_port}\n[mqtt]\nenabled = true\nprotocol = "5"\nhost = "127.0.0.1"\nport = {broker_port}\nusername = "nexus-fabric"\npassword_file = {json.dumps(str(d/"fabric.pass"))}\n[storage]\nenabled = true\nmin_free_mib = 1\n[health_ingest]\nenabled = true\nkey_files = {{ phosphor-adv = {json.dumps(str(keyfile))} }}\n')
        core=start(stack,[sys.executable,"-m","nh_nexus","--config",str(cfg),"run"],cwd=ROOT)
        wait_port(core_port,core)
        weather=d/"fourcast.toml"
        weather.write_text(f'[fourcast]\nbind = "127.0.0.1"\nport = {gw_port}\ncontact = {json.dumps(contact)}\nasync_cache = true\nhealth_core_port = {core_port}\n')
        env={**os.environ,"HTTPS_PROXY":f"http://127.0.0.1:{dead}","https_proxy":f"http://127.0.0.1:{dead}","NO_PROXY":"127.0.0.1,localhost","no_proxy":"127.0.0.1,localhost"}
        gateway=start(stack,[sys.executable,"-m","nh_nexus.fourcast","--config",str(weather)],cwd=ROOT,env=env)
        wait_port(gw_port,gateway)
        url=f"http://127.0.0.1:{gw_port}/v1/health"
        device="phosphor-adv"
        record={"schema":"NH-HEALTH-1","device":device,"boot_id":secrets.token_hex(16),"seq":1,
                "fw":"R03.9.0","uptime_s":42,"reset_reason":"POWERON","heap_min_free":42000,
                "battery":{"available":False},"charge":"UNKNOWN","power_profile":"ECO",
                "radio":{"profile":"OFF","tx":0,"rx":0,"cad_busy":0,"faults":0},
                "gnss":{"sats_seen":None,"cno_max_dbhz":None},"dropped":0,
                "metrics":{"heap_free":45000,"cpu_mhz":80,"cpu0_pct":None,"cpu1_pct":5}}
        # This is a deliberately generated signed test record, not device data.
        body=json.dumps(record).encode()
        ts=str(int(time.time()))
        sig="sha256="+hmac.new(key,canonical(device,ts,body),hashlib.sha256).hexdigest()
        headers={"Content-Type":"application/json","X-NH-Device":device,"X-NH-Ts":ts,"X-NH-Sig":sig}
        if synced:
            require(http(url,body,headers)[0]==204,"gateway signed POST 204")
            time.sleep(1.1)
            require(http(url,body,headers)[0]==200,"identical replay 200")
            time.sleep(1.1)
            require(http(url,body,{**headers,"X-NH-Sig":"sha256="+"0"*64})[0]==401,"bad signature 401")
            with sqlite3.connect(state/"device-health.sqlite") as db:
                require(db.execute("SELECT COUNT(*) FROM device_health").fetchone()[0]==1,"one stored health record")
                require(db.execute("SELECT last_seq FROM health_seq").fetchone()==(1,),"one persisted replay watermark")
            until=time.monotonic()+6
            item={}
            while time.monotonic()<until:
                code,raw,_=http(f"http://127.0.0.1:{core_port}/api/watchtower")
                item=json.loads(raw).get("device_health",{}).get(device,{})
                if item.get("data"):break
                time.sleep(.2)
            require(item.get("state")=="fresh" and item["data"]["metrics"]["cpu_mhz"]==80 and item["data"]["metrics"]["cpu0_pct"] is None,"loopback WATCHTOWER displays signed test measurements and unknowns")
        else:
            # Continue independent smoke checks, but never turn missing NTP
            # into a pass or inject a synchronized clock into the service.
            require(http(url,body,headers)[0]==503,"unsynchronized clock fails closed")
            with sqlite3.connect(state/"device-health.sqlite") as db:
                require(db.execute("SELECT COUNT(*) FROM device_health").fetchone()[0]==0,"no health record with unverified clock")
                require(db.execute("SELECT COUNT(*) FROM health_seq").fetchone()[0]==0,"no replay watermark with unverified clock")
            print("BLOCKED signed acceptance, replay and signature discrimination: clock not synchronized",flush=True)
        with contextlib.closing(Chronicle(d/"denied.sqlite")) as ch:
            ch.record("test","MESH STATUS",[{"v":1,"t":"hdr","boot":"aaaaaaaa","seq":1,"ok":True,"op":"status"}])
            c=make_paho_client({"username":"neon-reader","password_file":str(d/"reader.pass"),"protocol":"5"},"smoke-reader-"+secrets.token_hex(4))
            p=Publisher(ch,c,"test",["test"])
            ready=threading.Event()
            def connected(client,userdata,flags,reason,properties):
                p.on_connect(client,userdata,flags,reason,properties);ready.set()
            c.on_connect=connected;c.on_disconnect=p.on_disconnect
            c.connect("127.0.0.1",broker_port);c.loop_start()
            try:
                require(ready.wait(5) and p.connected,"real MQTT 5 reader connected")
                require(not p._send(T_SENTINEL_STATUS,b'{"test":true}',retain=True),"ACL-denied PUBACK rejected")
                require(p.flush()==0 and ch.stats()["unpublished"]==1,"denied outbox row preserved")
                observed=threading.Event()
                snapshots=[]
                def message(client,userdata,msg):
                    snapshots.append(json.loads(msg.payload));observed.set()
                c.on_message=message
                c.subscribe("night-heron/nexus/watchtower",qos=1)
                require(observed.wait(5),"real MQTT WATCHTOWER retained snapshot received")
                require(all("device_health" not in x for x in snapshots),"loopback-only device health excluded from MQTT")
            finally:c.disconnect();c.loop_stop()
        # GPS-form query avoids an external geocoder; the real HTTPS fetch
        # fails against the held non-listening proxy. No real location used.
        wurl=f"http://127.0.0.1:{gw_port}/v1/4cast?lat=0&lon=0"
        t=time.monotonic()
        code,_,headers=http(wurl)
        require(code==503 and headers.get("Retry-After")=="3","4CAST cold cache 503 retry")
        require(time.monotonic()-t<3,"4CAST returns without waiting for upstream")
        time.sleep(1.1)
        require(http(wurl)[0]==503,"4CAST unavailable upstream stays explicit")
        require(http(f"http://127.0.0.1:{core_port}/healthz")[0]==200,"real NEXUS health responsive")
        require(broker.poll() is None and core.poll() is None and gateway.poll() is None,"all three processes alive")
        # The CLI launches a second, isolated loopback broker. The live smoke
        # broker and any production configuration are never passed to its probe.
        # Point the commissioning check at the actual disposable gateway config.
        with cfg.open("a") as f:
            f.write(f'\n[doctor]\nfourcast_config = {json.dumps(str(weather))}\n')
        result=subprocess.run([sys.executable,"-m","nh_nexus","doctor","--config",str(cfg),"--json","--mqtt-acl"],cwd=ROOT,capture_output=True,text=True,timeout=30)
        report=json.loads(result.stdout)
        checks={x["id"]:x for x in report["checks"]}
        require(checks["C-05"]["status"]=="PASS","DOCTOR actual disposable positive/negative MQTT 5 ACL gate")
        require(checks["C-02"]["status"]=="PASS","DOCTOR actual credential ownership and permissions")
        require(checks["C-07"]["status"]=="PASS","DOCTOR actual loopback gateway and handoff configuration")
        print("DOCTOR check statuses:",json.dumps({k:v["status"] for k,v in checks.items()}),flush=True)
        require(synced,"actual clock synchronization required for acceptance qualification")

def wal_stress():
    # Short actual SQLite stress, not a 72-hour soak or a hardware test.
    with tempfile.TemporaryDirectory() as tmp:
        path=Path(tmp)/"chronicle.sqlite"
        with contextlib.closing(Chronicle(path)) as ch:
            b=Budget({"enabled":True,"max_observations":1000,"min_free_mib":1})
            b.initialize(ch.db)
            reader=sqlite3.connect(path,isolation_level=None)
            reader.execute("BEGIN")
            reader.execute("SELECT COUNT(*) FROM observations").fetchone()
            start=time.monotonic()
            seq=0;peak=0;released=False
            try:
                while time.monotonic()-start<15:
                    if not released and time.monotonic()-start>=7:
                        reader.execute("COMMIT");released=True
                    for _ in range(50):
                        seq+=1
                        ch.record("test","MESH STATUS",[{"v":1,"t":"hdr","boot":"aaaaaaaa","seq":seq,"ok":True,"op":"status"}])
                    b.enforce(ch.db,batch=500)
                    peak=max(peak,b.space(path)["wal_bytes"])
                    ch.db.execute("PRAGMA wal_checkpoint(PASSIVE)").fetchone()
                    time.sleep(.01)
                require(ch.stats()["unpublished"]<=1000,"bounded observation backlog")
                require(ch.db.execute("PRAGMA quick_check").fetchone()==("ok",),"SQLite quick_check")
                print(json.dumps({"kind":"actual_sqlite_stress_without_admission","duration_s":round(time.monotonic()-start,3),"writes":seq,"sampled_wal_peak_bytes":peak,"final_wal_bytes":b.space(path)["wal_bytes"]}),flush=True)
            finally:
                if not released:reader.execute("ROLLBACK")
                reader.close()

def pressure_stress():
    with tempfile.TemporaryDirectory() as tmp:
        path=Path(tmp)/"chronicle.sqlite"
        with contextlib.closing(Chronicle(path)) as ch:
            b=Budget({"enabled":True,"max_db_mib":8,"min_free_mib":1})
            b.initialize(ch.db)
            with contextlib.closing(sqlite3.connect(path,isolation_level=None)) as reader:
                reader.execute("BEGIN")
                reader.execute("SELECT COUNT(*) FROM observations").fetchone()
                started=time.monotonic()
                seq=0
                while time.monotonic()-started<10 and b.admit(ch.db,path,"observe:test"):
                    seq+=1
                    ch.record("test","MESH STATUS",[{"v":1,"t":"hdr","boot":"aaaaaaaa","seq":seq,"ok":True}])
                require(not b.admit(ch.db,path,"observe:test"),"storage admission paused under pinned WAL")
                b.checkpoint(ch.db,path)
                require(not b.admit(ch.db,path,"observe:test"),"pinned reader not forcibly evicted")
                peak=b.space(path)["wal_sampled_peak_bytes"]
                reader.execute("COMMIT")
                b.checkpoint(ch.db,path)
                require(b.admit(ch.db,path,"observe:test"),"storage admission resumed after reader released")
                require(ch.db.execute("SELECT episodes,started FROM storage_pauses").fetchone()==(1,None),"persistent pause transition recorded")
                print(json.dumps({"kind":"actual_guarded_wal_stress","writes":seq,"sampled_wal_peak_bytes":peak,"budget_bytes":b.max_bytes,"final_wal_bytes":b.space(path)["wal_bytes"]}),flush=True)

if __name__=="__main__":
    if sys.argv[1:]==["--wal-only"]:
        wal_stress()
        pressure_stress()
    elif not sys.argv[1:]:
        smoke()
    else:
        raise SystemExit("usage: qualification_smoke.py [--wal-only]")
