"""End-to-end MQTT test against a real Mosquitto with the shipped ACL file.
Skipped when mosquitto or paho-mqtt is not installed."""
import json
import os
import shutil
import socket
import subprocess
import sys
import tempfile
import threading
import time
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
sys.path.insert(0, str(HERE))

try:
    import paho.mqtt.client as mqtt
except ImportError:  # pragma: no cover
    mqtt = None

from test_nexus import FakeC5  # noqa: E402
from nh_nexus.service import load_config, run  # noqa: E402

MOSQ = shutil.which("mosquitto") or "/usr/sbin/mosquitto"
PASSWD = shutil.which("mosquitto_passwd") or "/usr/bin/mosquitto_passwd"


def free_port():
    with socket.socket() as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


@unittest.skipUnless(mqtt and os.path.exists(MOSQ) and os.path.exists(PASSWD), "mosquitto/paho not installed")
class TestBroker(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        d = Path(self.tmp.name)
        self.port = free_port()
        passwd = d / "passwd"
        for user, pw in (("nexus-fabric", "fabric-pw"), ("neon-reader", "reader-pw")):
            subprocess.run([PASSWD, "-b"] + (["-c"] if not passwd.exists() else []) + [str(passwd), user, pw], check=True,
                           capture_output=True)
        acl = d / "acl"
        acl.write_text((HERE.parent / "mosquitto/night-heron.acl.example").read_text())
        conf = d / "mosquitto.conf"
        conf.write_text(f"per_listener_settings true\nlistener {self.port} 127.0.0.1\nallow_anonymous false\n"
                        f"password_file {passwd}\nacl_file {acl}\n")
        os.chmod(passwd, 0o600)
        os.chmod(acl, 0o600)
        if os.geteuid() == 0:  # mosquitto drops root to its own account, as in deployment
            import pwd
            try:
                u = pwd.getpwnam("mosquitto")
                for path in (d, passwd, acl):
                    os.chown(path, u.pw_uid, u.pw_gid)
            except KeyError:
                pass
        self.broker = subprocess.Popen([MOSQ, "-c", str(conf)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        for _ in range(50):
            try:
                socket.create_connection(("127.0.0.1", self.port), timeout=0.2).close()
                break
            except OSError:
                time.sleep(0.1)
        (d / "fabric.pass").write_text("fabric-pw\n")
        self.dir = d

    def tearDown(self):
        self.broker.terminate()
        self.broker.wait(5)
        self.tmp.cleanup()

    def reader(self, user="neon-reader", pw="reader-pw"):
        got, ready = [], threading.Event()
        c = mqtt.Client(callback_api_version=mqtt.CallbackAPIVersion.VERSION2, client_id=f"t-{user}-{time.time()}")
        c.username_pw_set(user, pw)
        c.on_connect = lambda cl, u, f, rc, p=None: (cl.subscribe("night-heron/#", qos=1), ready.set())
        c.on_message = lambda cl, u, m: got.append((m.topic, json.loads(m.payload), m.retain))
        c.connect("127.0.0.1", self.port)
        c.loop_start()
        self.assertTrue(ready.wait(5))
        time.sleep(0.3)
        return c, got

    def test_nexus_publishes_under_acl(self):
        live, got = self.reader()
        c5 = FakeC5()
        c5.start()
        cfg = self.dir / "nexus.toml"
        cfg.write_text(f'[nexus]\nstate_dir = "{self.dir / "state"}"\n[health]\nbind = "127.0.0.1"\nport = 0\n'
                       f'[mqtt]\nenabled = true\nhost = "127.0.0.1"\nport = {self.port}\nusername = "nexus-fabric"\n'
                       f'password_file = "{self.dir / "fabric.pass"}"\n'
                       f'[[sentinel]]\nname = "sentinel"\nhost = "127.0.0.1"\nport = {c5.port}\npoll_seconds = 30\n')
        conf = load_config(str(cfg))
        # one cycle may run before the async MQTT connect completes; the outbox keeps the rows
        for _ in range(20):
            run(conf, once=True)
            if any(t == "night-heron/sentinel/mesh/observations" for t, _, _ in got):
                break
            time.sleep(0.2)
        time.sleep(0.5)
        live.loop_stop()
        c5.close()
        topics = {t for t, _, _ in got}
        self.assertIn("night-heron/sentinel/mesh/observations", topics)
        self.assertIn("night-heron/sentinel/status", topics)
        self.assertIn("night-heron/nexus/status", topics)
        obs = [p for t, p, _ in got if t.endswith("observations")]
        self.assertEqual({(o["source"], o["boot_id"]) for o in obs}, {("sentinel", "9f3a12bc")})
        self.assertNotIn("SHOULD-NEVER", json.dumps(got))
        # retained status survives for late subscribers; the LWT/offline message is the last nexus state
        late, late_got = self.reader()
        time.sleep(0.5)
        late.loop_stop()
        retained = {t: p for t, p, r in late_got if r}
        self.assertEqual(retained["night-heron/nexus/status"]["state"], "offline")
        self.assertEqual(set(retained["night-heron/sentinel/status"]["nodes"]), {"sentinel"})
        self.assertFalse(any(t.endswith("observations") for t in retained), "observations must not be retained")

    def test_mqtt5_denial_keeps_outbox(self):
        from nh_nexus.publisher import Publisher, make_paho_client, T_SENTINEL_STATUS
        from nh_nexus.chronicle import Chronicle
        secret=self.dir/"reader.pass"
        secret.write_text("reader-pw")
        ch=Chronicle(self.dir/"denied.sqlite")
        ch.record("sentinel","MESH STATUS",[{"v":1,"t":"hdr","boot":"aaaaaaaa","seq":1,"ok":True,"op":"status"}])
        c=make_paho_client({"username":"neon-reader","password_file":str(secret),"protocol":"5"},"t-denied-v5")
        self.assertEqual(c.protocol,mqtt.MQTTv5)
        pub=Publisher(ch,c,"test",["sentinel"],ack_timeout=3)
        ready=threading.Event()
        def connect(client,userdata,flags,reason,properties):
            pub.on_connect(client,userdata,flags,reason,properties)
            ready.set()
        c.on_connect=connect
        c.on_disconnect=pub.on_disconnect
        c.connect("127.0.0.1",self.port)
        c.loop_start()
        try:
            self.assertTrue(ready.wait(5))
            self.assertTrue(pub.connected)
            self.assertFalse(pub._send(T_SENTINEL_STATUS,b'{"forged":true}',retain=True))
            self.assertEqual(pub.flush(),0)
            self.assertEqual(ch.stats()["unpublished"],1)
        finally:
            c.disconnect();c.loop_stop();ch.close()

    def test_reader_cannot_publish(self):
        live, got = self.reader()
        bad = mqtt.Client(callback_api_version=mqtt.CallbackAPIVersion.VERSION2, client_id="t-bad")
        bad.username_pw_set("neon-reader", "reader-pw")
        bad.connect("127.0.0.1", self.port)
        bad.loop_start()
        bad.publish("night-heron/sentinel/status", b'{"forged":true}', qos=1, retain=True).wait_for_publish(3)
        time.sleep(0.5)
        bad.loop_stop()
        live.loop_stop()
        self.assertFalse(any(p.get("forged") for _, p, _ in got))


if __name__ == "__main__":
    unittest.main(verbosity=2)
