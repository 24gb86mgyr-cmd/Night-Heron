import sqlite3
import sys
import unittest
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from nh_nexus.continuity import history, project


class Continuity(unittest.TestCase):
    def setUp(self):
        self.db = sqlite3.connect(":memory:")
        self.addCleanup(self.db.close)
        self.db.executescript("""
        CREATE TABLE observations(id INTEGER PRIMARY KEY,source,received_at,boot_id,op,ok);
        CREATE TABLE transport_events(id INTEGER PRIMARY KEY,source,at,command);
        INSERT INTO observations VALUES(NULL,'other',99999,'a','status',1);
        INSERT INTO observations VALUES(NULL,'node',100,'a','status',1);
        INSERT INTO transport_events VALUES(NULL,'node',99990,'MESH ZB DEVICES');
        """)

    def report(self):
        return history(self.db, 'node', 130, 100000)

    def test_empty(self):
        r = self.report()
        self.assertEqual((r['samples'], r['failures'], r['last']), (0, 0, None))

    def test_recovery(self):
        self.db.executescript("""
        INSERT INTO observations VALUES(NULL,'node',99300,'first','status',1);
        INSERT INTO transport_events VALUES(NULL,'node',99400,'MESH CAPS');
        INSERT INTO observations VALUES(NULL,'node',99500,'first','status',0);
        INSERT INTO observations VALUES(NULL,'node',99999,'next','status',1);
        """)
        r = self.report()
        self.assertEqual((r['failures'], r['gaps'], r['boot_changes'], r['recoveries']), (2,1,1,1))
        self.assertIsNone(r['failed_since'])
        self.assertEqual(r['bins'][-1],7)
        self.assertNotIn("first", str(r))

    def test_stale_and_clock(self):
        self.db.execute("INSERT INTO transport_events VALUES(NULL,'node',99999,'MESH STATUS')")
        r = self.report()
        c = dict(received_at=99999, freshness='fresh', age_s=1, data={})
        snap = dict(ok=True, nodes={'node':{'channels':{'mesh_tcp':c}}})
        def state(t=100000):
            return project((100000, {'node':r}), snap, t)['nodes']['node']['state']
        self.assertEqual(state(), 'Poll failed')
        c['received_at'] = 100000
        self.assertEqual(state(), 'Fresh status')
        c['freshness'] = 'stale'
        self.assertEqual(state(), 'Stale')
        self.assertEqual(state(100091), 'Check NEXUS')
        self.assertEqual(state(99999), 'Check clock')
        snap['nodes'].clear()
        r['failed_since'] = None
        self.assertEqual(state(), 'Awaiting status')

    def test_truncation(self):
        from unittest.mock import patch
        self.db.executemany("INSERT INTO observations VALUES(NULL,'node',?,'a','status',1)",
                            [(99990,), (99991,), (99992,)])
        with patch("nh_nexus.continuity.LIMIT", 2):
            r = self.report()
            self.assertTrue(r['truncated'])
            self.assertEqual(r['samples'], 2)

    def test_loopback(self):
        from nh_nexus.convergence import State, http_server
        import json
        import time
        import threading
        import urllib.request
        state = State()
        state.beat("snapshot","running",60)
        now = time.time()
        state.set_view(dict(nodes={"node":{"channels":{}}},device_health={"private":{}}),
                       (now, {"node":self.report()}))
        srv = http_server(state, "127.0.0.1", 0)
        thread = threading.Thread(target=srv.serve_forever,daemon=True)
        thread.start()
        def fetch(path):
            with urllib.request.urlopen("http://127.0.0.1:%d%s" % (srv.server_port,path), timeout=2) as r:
                return r.read()
        try:
            self.assertIn(b"/api/atlas", fetch("/atlas"))
            body = fetch("/api/atlas")
            self.assertNotIn(b"private",body)
            self.assertEqual(json.loads(body)["nodes"]["node"]["state"],"Awaiting status")
            self.assertNotIn(b"boot_changes",fetch("/api/watchtower"))
        finally:
            srv.shutdown()
            srv.server_close()
            thread.join()

    def test_chronicle_boot_isolation_and_recovery(self):
        from tempfile import TemporaryDirectory
        from nh_nexus.chronicle import Chronicle
        from nh_nexus.convergence import watchtower
        import json
        with TemporaryDirectory() as tmp:
            ch = Chronicle(Path(tmp)/"history.sqlite", clock=lambda: 99990)
            try:
                def record(boot, op, seq, at):
                    return ch.record('node', 'MESH '+op.upper(), [
                        dict(v=1, t='hdr', op=op, ok=True, boot=boot, seq=seq, up=2000, profile='zigbee'),
                        dict(t=op, heap=32000)], at)
                def capture():
                    snap = watchtower(ch, {'node'}, {'node':130}, 100000)
                    snap['ok'] = True
                    row = history(ch.db, 'node', 130, 100000)
                    return project((100000, {'node':row}), snap, 100000)['nodes']['node']
                self.assertTrue(record('aaaaaaaa','status',1,99960))
                self.assertFalse(record('aaaaaaaa','status',1,99970))
                self.assertTrue(record('bbbbbbbb','caps',1,99980))
                self.assertEqual(capture()['state'],'Awaiting status')
                ch.transport_error('node','MESH STATUS','sensitive text')
                self.assertEqual(capture()['state'],'Poll failed')
                self.assertTrue(record('bbbbbbbb','status',2,99995))
                r = capture()
                self.assertEqual((r['samples'],r['recoveries'],r['boot_changes']), (2,1,1))
                self.assertEqual(r['state'],'Fresh status')
                for value in ('aaaaaaaa','bbbbbbbb','sensitive text'):
                    self.assertNotIn(value,json.dumps(r))
            finally:
                ch.close()

    def test_watchtower_and_atlas_recover_after_backward_clock_step(self):
        from tempfile import TemporaryDirectory
        from nh_nexus.chronicle import Chronicle
        from nh_nexus.convergence import watchtower

        with TemporaryDirectory() as tmp:
            ch = Chronicle(Path(tmp) / "history.sqlite")
            try:
                def record(boot, seq, at, heap):
                    ch.record('node', 'MESH STATUS', [
                        dict(v=1, t='hdr', op='status', ok=True, boot=boot,
                             seq=seq, up=2000, profile='zigbee'),
                        dict(t='status', heap=heap)], at)

                record('aaaaaaaa', 1, 107200, 32000)
                self.assertTrue(history(ch.db, 'node', 130, 100000)['clock_uncertain'])
                record('aaaaaaaa', 2, 99990, 31000)
                current = watchtower(ch, {'node'}, {'node': 130}, 100000)
                channel = current['nodes']['node']['channels']['mesh_tcp']
                self.assertEqual((channel['sequence'], channel['freshness']), (2, 'fresh'))
                self.assertEqual(ch.latest('node')['status']['heap'], 31000)

                record('bbbbbbbb', 1, 99995, 30000)
                current = watchtower(ch, {'node'}, {'node': 130}, 100000)
                channel = current['nodes']['node']['channels']['mesh_tcp']
                self.assertEqual(channel['boot_id'], 'bbbbbbbb')
                self.assertEqual(ch.latest('node')['boot_id'], 'bbbbbbbb')

                current['ok'] = True
                row = history(ch.db, 'node', 130, 100000)
                self.assertEqual(row['samples'], 2)
                self.assertFalse(row['clock_uncertain'])
                atlas = project((100000, {'node': row}), current, 100000)
                self.assertEqual(atlas['nodes']['node']['state'], 'Fresh status')
            finally:
                ch.close()
