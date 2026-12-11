"""Actual authenticated broker and subscriber integration; C5 is a fixture."""
import socket
import time
import unittest

import paho.mqtt.client as mqtt
from mqtt_fabric import Fabric, local_broker, observation, valid_observation, OBS, AVAIL


def wait(predicate, timeout=10):
    end=time.monotonic()+timeout
    while time.monotonic()<end:
        if predicate():
            return True
        time.sleep(.05)
    return False


class FabricTests(unittest.TestCase):
    def test_freshness(self):
        now=time.time()
        v=observation({"state":"ONLINE","rtt_ms":12},"boot",1)
        self.assertTrue(valid_observation(v,"boot",now))
        self.assertFalse(valid_observation(v,"other",now))
        self.assertFalse(valid_observation(v,"boot",now+70))
        self.assertFalse(valid_observation(dict(v,seq=True),"boot",now))

    def test_real_broker(self):
        with socket.socket() as reserve:
            reserve.bind(("127.0.0.1",0))
            port=reserve.getsockname()[1]
        with local_broker(port) as (pub,sub,process):
            raw={"state":"ONLINE","detail":"fixture","rtt_ms":24}
            fabric=Fabric(lambda:dict(raw),port,pub,sub,interval=.3)
            fabric.start()
            try:
                self.assertTrue(wait(lambda:fabric.status()["delivery"]=="VERIFIED"),fabric.status())
                self.assertEqual(fabric.status()["observation"]["rtt_ms"],24)
                # Separate late subscriber must receive retained observation and gateway availability.
                seen={}
                c=mqtt.Client(mqtt.CallbackAPIVersion.VERSION2)
                c.username_pw_set("nh-observer",sub)
                c.on_connect=lambda c,u,f,r,p:c.subscribe([(OBS,1),(AVAIL,1)])
                c.on_message=lambda c,u,m:seen.update({m.topic:(m.retain,m.payload)})
                c.connect("127.0.0.1",port,20)
                c.loop_start()
                try:
                    self.assertTrue(wait(lambda:OBS in seen and AVAIL in seen))
                    self.assertTrue(seen[AVAIL][0])
                    self.assertIn(b'"ONLINE"',seen[AVAIL][1])
                    raw.update(state="UNREACHABLE",detail="fixture failure")
                    self.assertTrue(wait(lambda:(fabric.status()["observation"] or {}).get("state")=="UNREACHABLE"))
                    self.assertEqual(fabric.status()["broker"],"CONNECTED")
                    fabric.close()
                    self.assertTrue(wait(lambda:b'"OFFLINE"' in seen.get(AVAIL,(False,b''))[1]))
                finally:
                    c.disconnect()
                    c.loop_stop()
            finally:
                if not fabric.halt.is_set():
                    fabric.close()


if __name__=="__main__":
    unittest.main()
