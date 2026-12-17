"""Exercise ACL policy on a new disposable loopback Mosquitto only.
Never reads configured broker credentials or connects to its endpoint.
"""
import contextlib
import json
import os
import secrets
import shutil
import socket
import subprocess
import tempfile
import threading
import time
from pathlib import Path
from .chronicle import Chronicle
from .publisher import Publisher,make_paho_client,T_OBSERVATIONS

def probe_acl(acl_path):
    if os.geteuid()==0:
        raise ValueError("run disposable ACL test as an unprivileged user")
    broker=shutil.which("mosquitto")
    passwd=shutil.which("mosquitto_passwd")
    if not broker or not passwd:
        raise ValueError("disposable broker dependencies unavailable")
    # Copy a regular, bounded ACL file, never the production broker config.
    acl_path=Path(acl_path)
    if not acl_path.is_file() or acl_path.stat().st_size>65536:
        raise ValueError("ACL file unavailable or oversized")
    with tempfile.TemporaryDirectory() as tmp,contextlib.ExitStack() as stack:
        d=Path(tmp)
        acl=d/"acl"
        acl.write_bytes(acl_path.read_bytes())
        pw=d/"passwd"
        creds={}
        for name in ("nexus-fabric","neon-reader"):
            secret=secrets.token_hex(24)
            subprocess.run([passwd,"-b"]+(["-c"] if not pw.exists() else [])+[str(pw),name,secret],
                           check=True,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL,timeout=5)
            p=d/(name+".pass")
            p.write_text(secret+"\n");p.chmod(0o600)
            creds[name]=p
        with socket.socket() as reservation:
            reservation.bind(("127.0.0.1",0))
            port=reservation.getsockname()[1]
        conf=d/"mosquitto.conf"
        conf.write_text(f"listener {port} 127.0.0.1\nallow_anonymous false\npassword_file {pw}\nacl_file {acl}\n")
        p=subprocess.Popen([broker,"-c",str(conf)],stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
        def terminate():
            if p.poll() is None:
                p.terminate()
                try:p.wait(5)
                except subprocess.TimeoutExpired:p.kill();p.wait()
        stack.callback(terminate)
        until=time.monotonic()+5
        while True:
            if p.poll() is not None or time.monotonic()>=until:raise RuntimeError("disposable broker start failed")
            try:
                with socket.create_connection(("127.0.0.1",port),timeout=.2):break
            except OSError:time.sleep(.05)
        ch=stack.enter_context(contextlib.closing(Chronicle(d/"probe.sqlite")))
        def connect(name):
            c=make_paho_client({"protocol":"5","username":name,"password_file":str(creds[name])},"doctor-"+secrets.token_hex(6))
            pub=Publisher(ch,c,"doctor",[],ack_timeout=3)
            ready=threading.Event()
            def on_connect(client,userdata,flags,reason,properties):
                pub.on_connect(client,userdata,flags,reason,properties);ready.set()
            c.on_connect=on_connect;c.on_disconnect=pub.on_disconnect
            c.connect("127.0.0.1",port)
            c.loop_start()
            def stop():
                c.disconnect();c.loop_stop()
            stack.callback(stop)
            if not ready.wait(5) or not pub.connected:raise RuntimeError("ACL account authentication failed")
            return c,pub
        reader,denied=connect("neon-reader")
        _,allowed=connect("nexus-fabric")
        messages=[]
        sub=threading.Event()
        seen=threading.Event()
        sub_ok=[]
        def subscribed(client,userdata,mid,reasons,properties):
            sub_ok.append(bool(reasons) and all(not x.is_failure for x in reasons));sub.set()
        def on_message(client,userdata,msg):
            if msg.topic==T_OBSERVATIONS:
                messages.append(msg.payload);seen.set()
        reader.on_subscribe=subscribed;reader.on_message=on_message
        reader.subscribe(T_OBSERVATIONS,qos=1)
        if not sub.wait(5) or not sub_ok[-1]:return False
        positive=json.dumps({"doctor_canary":secrets.token_hex(16)}).encode()
        negative=json.dumps({"doctor_denied":secrets.token_hex(16)}).encode()
        if not allowed._send(T_OBSERVATIONS,positive):return False
        if not seen.wait(5) or positive not in messages:return False
        if denied._send(T_OBSERVATIONS,negative):return False
        # Denial is determined by MQTT 5 PUBACK. Also verify the reader
        # did not receive the forbidden message.
        time.sleep(.3)
        return negative not in messages and p.poll() is None
