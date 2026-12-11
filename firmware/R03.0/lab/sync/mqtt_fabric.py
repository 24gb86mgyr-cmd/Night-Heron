"""Night Heron MQTT fabric: local authenticated broker, observation-only gateway.
No remote command topics, no C5 firmware change, no USB dependency.
"""
import argparse
from collections import deque
from contextlib import contextmanager
import json
import os
from pathlib import Path
import secrets
import shutil
import signal
import socket
import subprocess
import tempfile
import threading
import time
import webbrowser

import paho.mqtt.client as mqtt

from lab_server import make_server

OBS = "nh/v1/c5/observation"
AVAIL = "nh/v1/gateway/availability"
MAX_AGE = 65
STATES = {"ONLINE", "UNVERIFIED", "UNREACHABLE"}


def encode(value):
    return json.dumps(value, separators=(",", ":"), allow_nan=False)


def observation(raw, boot, seq):
    state = raw.get("state")
    if state not in STATES:
        state = "UNVERIFIED"
    result = {"schema":1, "source":"host-framed-ping", "boot":boot,
              "seq":seq, "observed_at":time.time()-max(0,raw.get("age_ms",0))/1000,
              "endpoint":raw.get("endpoint","10.0.0.92:2323"), "state":state,
              "detail":str(raw.get("detail",""))[:120]}
    if state == "ONLINE" and type(raw.get("rtt_ms")) is int:
        result["rtt_ms"] = raw["rtt_ms"]
    return result


def valid_observation(value, boot, now):
    if not isinstance(value,dict):
        return False
    ts = value.get("observed_at")
    return (value.get("schema")==1 and value.get("source")=="host-framed-ping"
            and value.get("boot")==boot and type(value.get("seq")) is int
            and value["seq"]>0 and type(ts) in (int,float)
            and -2 <= now-ts <= MAX_AGE and value.get("state") in STATES
            and value.get("endpoint")=="10.0.0.92:2323")


@contextmanager
def local_broker(port=18883):
    """Dedicated broker; never changes the system broker or exposes a LAN listener."""
    if os.geteuid()==0:
        raise RuntimeError("Run Night Heron as your normal user, not root.")
    for name in ("mosquitto","mosquitto_passwd"):
        if not shutil.which(name):
            raise RuntimeError("Install Mosquitto first (on macOS: brew install mosquitto).")
    with tempfile.TemporaryDirectory(prefix="nh-fabric-",dir="/tmp") as folder:
        root=Path(folder)
        pub,sub=secrets.token_urlsafe(32),secrets.token_urlsafe(32)
        passwd=root/"passwords"
        fd=os.open(passwd,os.O_WRONLY|os.O_CREAT|os.O_EXCL,0o600)
        with os.fdopen(fd,"w") as out:
            out.write("nh-publisher:"+pub+"\nnh-observer:"+sub+"\n")
        # Convert exactly once, without passing passwords as process arguments.
        subprocess.run(["mosquitto_passwd","-U",str(passwd)],check=True)
        acl=root/"acl"
        acl.write_text("user nh-publisher\ntopic write "+OBS+"\ntopic write "+AVAIL+
                       "\nuser nh-observer\ntopic read "+OBS+"\ntopic read "+AVAIL+"\n")
        conf=root/"broker.conf"
        conf.write_text(f"listener {port} 127.0.0.1\nallow_anonymous false\n"
                        f"password_file {passwd}\nacl_file {acl}\npersistence false\n"
                        "max_connections 8\nmessage_size_limit 4096\n")
        with (root/"broker.log").open("w+") as log:
            process=subprocess.Popen(["mosquitto","-c",str(conf)],stdout=log,stderr=log)
            try:
                deadline=time.monotonic()+5
                while time.monotonic()<deadline:
                    if process.poll() is not None:
                        raise RuntimeError("Dedicated broker failed to start; check port "+str(port))
                    try:
                        with socket.create_connection(("127.0.0.1",port),timeout=.2):
                            break
                    except OSError:
                        time.sleep(.1)
                else:
                    raise RuntimeError("Dedicated broker startup timed out.")
                # A listener already running could satisfy the socket check. Never use it.
                time.sleep(.25)
                if process.poll() is not None:
                    raise RuntimeError("Dedicated broker exited; port may be occupied.")
                yield pub,sub,process
            finally:
                if process.poll() is None:
                    process.terminate()
                    try:
                        process.wait(3)
                    except subprocess.TimeoutExpired:
                        process.kill()
                        process.wait()


class Fabric:
    def __init__(self, check, port, pub_password, sub_password, interval=30):
        self.check=check
        self.port=port
        self.interval=interval
        self.boot=secrets.token_hex(8)
        self.seq=0
        self.lock=threading.Lock()
        self.halt=threading.Event()
        self.wake=threading.Event()
        self.pub_up=self.sub_up=False
        self.last=None
        self.last_rx=0
        self.history=deque(maxlen=120)
        self.publisher=self.client("publisher",pub_password)
        self.observer=self.client("observer",sub_password)
        self.publisher.will_set(AVAIL,encode({"schema":1,"boot":self.boot,"state":"OFFLINE"}),qos=1,retain=True)
        self.publisher.on_connect=self.pub_connect
        self.publisher.on_disconnect=self.pub_disconnect
        self.observer.on_connect=self.sub_connect
        self.observer.on_disconnect=self.sub_disconnect
        self.observer.on_message=self.received
        self.worker=threading.Thread(target=self.run,name="nh-c5-observer",daemon=True)

    def client(self,role,password):
        c=mqtt.Client(mqtt.CallbackAPIVersion.VERSION2,client_id="nh-"+role+"-"+self.boot,protocol=mqtt.MQTTv311)
        c.username_pw_set("nh-"+role,password)
        c.reconnect_delay_set(1,15)
        c.max_inflight_messages_set(2)
        c.max_queued_messages_set(4)
        return c

    def pub_connect(self,c,u,f,reason,properties):
        with self.lock:
            self.pub_up=not reason.is_failure
        if not reason.is_failure:
            c.publish(AVAIL,encode({"schema":1,"boot":self.boot,"state":"ONLINE"}),qos=1,retain=True)
        self.wake.set()

    def pub_disconnect(self,c,u,f,reason,properties):
        with self.lock:
            self.pub_up=False

    def sub_connect(self,c,u,f,reason,properties):
        with self.lock:
            self.sub_up=not reason.is_failure
        if not reason.is_failure:
            c.subscribe(OBS,qos=1)

    def sub_disconnect(self,c,u,f,reason,properties):
        with self.lock:
            self.sub_up=False

    def received(self,c,u,msg):
        if msg.topic!=OBS or len(msg.payload)>4096:
            return
        try:
            value=json.loads(msg.payload)
        except (ValueError,UnicodeError):
            return
        if not valid_observation(value,self.boot,time.time()):
            return
        with self.lock:
            if self.last and value["seq"]<=self.last["seq"]:
                return
            self.last=value
            self.last_rx=time.monotonic()
            self.history.append(value)

    def start(self):
        for c in (self.observer,self.publisher):
            c.connect_async("127.0.0.1",self.port,keepalive=20)
            c.loop_start()
        self.worker.start()

    def run(self):
        while not self.halt.is_set():
            try:
                raw=self.check()
            except Exception:
                raw={"state":"UNVERIFIED","detail":"Health helper error"}
            self.seq+=1
            value=observation(raw,self.boot,self.seq)
            with self.lock:
                ready=self.pub_up
            if ready and not self.halt.is_set():
                self.publisher.publish(OBS,encode(value),qos=1,retain=True)
            self.wake.wait(self.interval)
            self.wake.clear()

    def status(self):
        with self.lock:
            live=self.pub_up and self.sub_up
            fresh=bool(self.last and time.monotonic()-self.last_rx<=MAX_AGE
                       and valid_observation(self.last,self.boot,time.time()))
            return {"schema":1,"broker":"CONNECTED" if live else "DISCONNECTED",
                    "delivery":"VERIFIED" if live and fresh else "STALE" if self.last else "WAITING",
                    "observation":dict(self.last) if live and fresh else None,
                    "history":[dict(v) for v in self.history],
                    "retained_topic":OBS,"availability_topic":AVAIL}

    def close(self):
        self.halt.set()
        self.wake.set()
        if self.worker.is_alive():
            self.worker.join(4)
        if self.publisher.is_connected():
            try:
                info=self.publisher.publish(AVAIL,encode({"schema":1,"boot":self.boot,"state":"OFFLINE"}),qos=1,retain=True)
                info.wait_for_publish(timeout=2)
            except (RuntimeError,ValueError):
                pass
        for c in (self.publisher,self.observer):
            c.disconnect()
            c.loop_stop()


def main():
    ap=argparse.ArgumentParser()
    ap.add_argument("--port",type=int,default=8765)
    ap.add_argument("--broker-port",type=int,default=18883)
    ap.add_argument("--no-browser",action="store_true")
    args=ap.parse_args()
    def stop(signum,frame):
        raise KeyboardInterrupt
    signal.signal(signal.SIGTERM,stop)
    try:
        with make_server(args.port) as server:
            with local_broker(args.broker_port) as (pub,sub,broker):
                fabric=Fabric(server.health.get,args.broker_port,pub,sub)
                server.fabric=fabric
                fabric.start()
                try:
                    url=f"http://127.0.0.1:{server.server_port}/"
                    print("Night Heron MQTT Fabric / "+url,flush=True)
                    print("Authenticated broker at 127.0.0.1:"+str(args.broker_port)+"; Ctrl-C stops the fabric.",flush=True)
                    if not args.no_browser:
                        webbrowser.open(url)
                    server.serve_forever()
                finally:
                    fabric.close()
    except KeyboardInterrupt:
        pass


if __name__=="__main__":
    main()
