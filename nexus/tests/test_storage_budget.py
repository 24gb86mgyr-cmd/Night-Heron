import tempfile
import unittest
from pathlib import Path
import sys
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from nh_nexus.chronicle import Chronicle
from nh_nexus.storage_budget import Budget

class TestBudget(unittest.TestCase):
    def test_outbox_gap_and_restart(self):
        with tempfile.TemporaryDirectory() as d:
            path=Path(d)/"c.sqlite"
            ch=Chronicle(path)
            b=Budget({"enabled":True,"max_observations":2,"max_jobs":1,"max_age_days":14,"max_gap_rows":1})
            b.initialize(ch.db)
            now=1800000000
            for seq in range(1,6):
                ch.record("s","MESH STATUS",[{"v":1,"t":"hdr","boot":"aabbccdd","seq":seq,"ok":True}],received_at=now if seq>1 else now-15*86400)
            self.assertEqual(b.enforce(ch.db,now),3)
            self.assertEqual(ch.stats()["unpublished"],2)
            self.assertEqual(sum(b.status(ch.db,path)["dropped"].values()),3)
            self.assertEqual(ch.db.execute("SELECT COUNT(*) FROM outbox_gaps").fetchone()[0],1)
            ch.close()
            ch=Chronicle(path)
            self.assertEqual(sum(b.status(ch.db,path)["dropped"].values()),3)
            self.assertEqual(b.enforce(ch.db,now),0)
            ch.close()
    def test_disabled_and_invalid(self):
        self.assertFalse(Budget({}).enabled)
        with self.assertRaises(ValueError):Budget({"max_jobs":True})
