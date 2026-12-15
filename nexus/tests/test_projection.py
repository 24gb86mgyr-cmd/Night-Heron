import json
import tempfile
import unittest
import sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from nh_nexus.chronicle import Chronicle
from nh_nexus.projection import published_observation,records
from nh_nexus.publisher import Publisher
from nh_nexus.convergence import watchtower
from test_nexus import FakeMqtt

class TestProjection(unittest.TestCase):
    def test_boundaries(self):
        with tempfile.TemporaryDirectory() as d:
            ch=Chronicle(Path(d)/"c.sqlite")
            hdr={"v":1,"t":"hdr","boot":"aabbccdd","seq":1,"ok":True,"op":"status","detail":"CANARY","fw":"v8.0.0-mesh-zigbee"}
            self.assertTrue(ch.record("node","MESH STATUS",[hdr,{"t":"status","heap":42000,"gov":"CANARY","latitude":42,"nested":{"msg":"CANARY"}},{"t":"wifi","up":True,"ip":"CANARY"},{"t":"x","msg":"CANARY"}]))
            self.assertNotIn("CANARY",str(ch.db.execute("SELECT detail,records FROM observations").fetchall()))
            # Simulate a row from an older release.
            ch.db.execute("UPDATE observations SET detail='CANARY',records=?",(json.dumps([{"t":"status","heap":42000,"fault":"CANARY"}]),))
            mq=FakeMqtt();pub=Publisher(ch,mq,"test",["node"]);pub.on_connect(mq,None,None,0);pub.flush()
            self.assertNotIn("CANARY",json.dumps(mq.published))
            self.assertNotIn("CANARY",json.dumps(watchtower(ch,{"node"},{},ch.clock())))
            out=Path(d)/"out";ch.export(out);self.assertNotIn("CANARY",out.read_text())
            ch.close()
    def test_stable_id_and_ack_lease(self):
        with tempfile.TemporaryDirectory() as d:
            ch=Chronicle(Path(d)/"c.sqlite")
            hdr={"v":1,"t":"hdr","boot":"aabbccdd","seq":1,"ok":True}
            ch.record("node","MESH STATUS",[hdr])
            a=ch.unpublished_observations()[0]
            self.assertEqual(published_observation(a)["obs_id"],"node/aabbccdd/1")
            ch.db.execute("DELETE FROM observations")
            ch.record("node","MESH STATUS",[dict(hdr,seq=2)])
            ch.mark_observation_published(a["id"],(a["source"],a["boot_id"],a["sequence"]))
            self.assertEqual(ch.stats()["unpublished"],1)
            ch.close()
    def test_nested_unknown(self):
        self.assertEqual(records([{"t":"wifi","up":True,"ssid":"CANARY","rssi":5}]),([{"t":"wifi","up":True}],2))
