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

    def test_bounded_history_and_persistent_pause(self):
        with tempfile.TemporaryDirectory() as d:
            path=Path(d)/"c.sqlite"
            ch=Chronicle(path)
            b=Budget({"enabled":True,"max_telemetry":2,"max_transport_events":2,"min_free_mib":1})
            b.initialize(ch.db)
            for seq in range(1,8):
                ch.add_telemetry("s","aabbccdd",seq,1800000000+seq,{"heap_free":100})
                ch.transport_error("s","PING","failure")
            self.assertFalse(b.admit(ch.db,path,"history",now=10))
            self.assertFalse(b.admit(ch.db,path,"history",now=20))
            self.assertEqual(b.enforce(ch.db,batch=2),4)
            self.assertEqual(ch.stats()["telemetry"],5)
            self.assertFalse(b.admit(ch.db,path,"history",now=30))
            b.enforce(ch.db,batch=2)
            b.enforce(ch.db,batch=2)
            self.assertTrue(b.admit(ch.db,path,"history",now=40))
            self.assertEqual(ch.stats()["telemetry"],2)
            self.assertEqual(ch.stats()["transport_events"],2)
            ch.close()
            ch=Chronicle(path)
            self.assertEqual(ch.db.execute("SELECT started,episodes,seconds FROM storage_pauses").fetchone(),(None,1,30))
            ch.close()

    def test_pinned_reader_admission_and_recovery(self):
        import sqlite3
        with tempfile.TemporaryDirectory() as d:
            path=Path(d)/"chronicle.sqlite"
            ch=Chronicle(path)
            b=Budget({"enabled":True,"max_db_mib":2,"min_free_mib":1,"max_observations":100000})
            b.initialize(ch.db)
            reader=sqlite3.connect(path,isolation_level=None)
            try:
                reader.execute("BEGIN")
                reader.execute("SELECT COUNT(*) FROM observations").fetchone()
                seq=0
                while b.admit(ch.db,path,"observe:test") and seq<5000:
                    seq+=1
                    ch.record("test","MESH STATUS",[{"v":1,"t":"hdr","boot":"aaaaaaaa","seq":seq,"ok":True}])
                self.assertGreater(seq,0)
                self.assertFalse(b.admit(ch.db,path,"observe:test"))
                b.checkpoint(ch.db,path)
                self.assertFalse(b.admit(ch.db,path,"observe:test"))
                reader.execute("COMMIT")
                b.checkpoint(ch.db,path)
                self.assertTrue(b.admit(ch.db,path,"observe:test"))
                self.assertEqual(ch.db.execute("SELECT episodes,started FROM storage_pauses").fetchone(),(1,None))
                self.assertEqual(ch.db.execute("PRAGMA quick_check").fetchone(),("ok",))
            finally:
                reader.close()
                ch.close()

    def test_reply_and_job_update_roll_back_together(self):
        with tempfile.TemporaryDirectory() as d:
            ch=Chronicle(Path(d)/"chronicle.sqlite")
            try:
                ch.db.execute("CREATE TRIGGER fail_job BEFORE INSERT ON jobs BEGIN SELECT RAISE(ABORT,'test'); END")
                import sqlite3
                with self.assertRaises(sqlite3.IntegrityError):
                    ch.record("test","MESH STATUS",[{"v":1,"t":"hdr","boot":"aaaaaaaa","seq":1,"ok":True},{"t":"job","job":"aaaaaaaa-1","state":"running","code":"OK"}])
                self.assertEqual(ch.stats()["observations"],0)
                self.assertEqual(ch.stats()["jobs"],0)
            finally:ch.close()
