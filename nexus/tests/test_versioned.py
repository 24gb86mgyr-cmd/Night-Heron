import sys
import tempfile
import unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from nh_nexus.chronicle import Chronicle
from nh_nexus.publisher import Publisher,T_V1_OBS,T_V1_JOB
from test_nexus import FakeMqtt

class TestVersioned(unittest.TestCase):
    def test_boot_scoped_jobs_and_ids(self):
        with tempfile.TemporaryDirectory() as d:
            ch=Chronicle(Path(d)/"c.sqlite")
            hdr={"v":1,"t":"hdr","boot":"aabbccdd","seq":1,"ok":True,"op":"start"}
            job={"t":"job","job":"aabbccdd-1","state":"running","code":"OK"}
            ch.record("node","MESH START ZB SCAN",[hdr,job])
            ch.record("node","MESH START ZB SCAN",[dict(hdr,boot="bbccddee"),job])
            self.assertEqual(ch.stats()["jobs"],2)
            mq=FakeMqtt();pub=Publisher(ch,mq,"test",["node"],versioned=True)
            pub.on_connect(mq,None,None,0);pub.flush()
            jobs=[p for t,p,*_ in mq.published if t==T_V1_JOB]
            obs=[p for t,p,*_ in mq.published if t==T_V1_OBS]
            self.assertEqual(len({j["job_id"] for j in jobs}),2)
            self.assertEqual(len({o["obs_id"] for o in obs}),2)
            self.assertEqual({j["event_seq"] for j in jobs},{1})
            ch.record("node","MESH POLL AABBCCDD-1",[dict(hdr,seq=2,op="poll"),dict(job,state="done")])
            j=ch.unpublished_jobs()[0]
            self.assertEqual(j["event_seq"],2)
            ch.mark_job_published("node",j["token"],"running","OK",j["boot_id"],1)
            self.assertEqual(len(ch.unpublished_jobs()),1)
            pub.flush()
            self.assertEqual(len(ch.unpublished_jobs()),0)
            ch.close()
