import sys
import threading
import unittest
from pathlib import Path
HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE.parent))
sys.path.insert(0,str(HERE))
from c5_replay import server,load
from nh_nexus import nhmesh

class TestCaptureReplay(unittest.TestCase):
    def test_version_and_ping(self):
        root=HERE/"fixtures/c5/v7.1.1"
        self.assertEqual(set(load(root)),{"VERSION","PING"})
        with server(root) as srv:
            thread=threading.Thread(target=srv.serve_forever,daemon=True)
            thread.start()
            try:
                v=nhmesh.request("127.0.0.1","VERSION",srv.server_address[1],3)
                p=nhmesh.request("127.0.0.1","PING",srv.server_address[1],3)
                self.assertEqual(v.lines,["ESP32-C5 BRIDGE VERSION: v7.1.1-ble-health-core4-candidate"])
                self.assertEqual(p.lines,["PONG FROM ESP32-C5"])
            finally:srv.shutdown();thread.join()
