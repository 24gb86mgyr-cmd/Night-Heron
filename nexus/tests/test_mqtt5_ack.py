import tempfile
import unittest
from pathlib import Path
from types import SimpleNamespace
from nh_nexus.publisher import Publisher
from nh_nexus.chronicle import Chronicle

class Fake:
    protocol=5
    def __init__(self):self.reason=False;self.callback=True;self.mid=7
    def will_set(self,*a,**k):pass
    def publish(self,*a,**k):
        # Deliberately invoke on_publish BEFORE returning the message info.
        if self.callback:self.on_publish(self,None,self.mid,SimpleNamespace(is_failure=self.reason))
        return SimpleNamespace(mid=self.mid,rc=0,wait_for_publish=lambda timeout:None,is_published=lambda:True)

class TestAck(unittest.TestCase):
    def test_early_denied_missing_and_mid_reuse(self):
        with tempfile.TemporaryDirectory() as tmp:
            ch=Chronicle(Path(tmp)/"c.sqlite")
            try:
                c=Fake();p=Publisher(ch,c,"test",[])
                p.on_connect(c,None,None,0)
                self.assertTrue(p._send("topic",b"{}"))
                c.reason=True
                self.assertFalse(p._send("topic",b"{}"))
                c.reason=False;c.callback=False
                self.assertFalse(p._send("topic",b"{}"))
                c.callback=True
                self.assertTrue(p._send("topic",b"{}"))
                p.on_disconnect(c,None,None,0)
                self.assertFalse(p._send("topic",b"{}"))
            finally:ch.close()
