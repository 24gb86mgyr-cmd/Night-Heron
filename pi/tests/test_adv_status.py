import errno
import importlib.machinery
import importlib.util
import os
from pathlib import Path
import pty
import threading
import time
import unittest

script = Path(__file__).resolve().parents[1] / 'adv-status'
loader = importlib.machinery.SourceFileLoader('adv_status', str(script))
adv = importlib.util.module_from_spec(importlib.util.spec_from_loader(loader.name, loader))
loader.exec_module(adv)


class UsbStatus(unittest.TestCase):
    def test_reads_only_fixed_commands_and_excludes_location(self):
        master, slave = pty.openpty()
        self.addCleanup(os.close, slave)
        self.addCleanup(os.close, master)
        replies = {
            b'\x01': b'ERR line too long or non-ASCII',
            b'VERSION': b'Night Heron ADV R03.2 / CLI4',
            b'GPS STATUS': b'FIX=LIVE quality=1 satellites=7\r\nLAT=42.000001 LON=-70.000001 AGE_MS=250 UTC=X',
        }
        seen = []

        def device():
            pending = b''
            for _ in replies:
                while b'\n' not in pending:
                    try:
                        pending += os.read(master, 256)
                    except OSError as exc:
                        if exc.errno != errno.EIO:
                            raise
                        time.sleep(0.005)
                command, pending = pending.split(b'\n', 1)
                seen.append(command)
                os.write(master, replies.get(command, b'UNKNOWN') + b'\r\nNH')
                os.write(master, b'> ')

        thread = threading.Thread(target=device, daemon=True)
        thread.start()
        result = adv.query(os.ttyname(slave), 'gnss')
        thread.join(timeout=1)
        self.assertEqual(seen, list(replies))
        self.assertEqual(result['gnss'], {'fix': 'LIVE', 'quality': 1, 'satellites': 7, 'fix_age_ms': 250})
        self.assertNotIn('42.000001', str(result))

    def test_unknown_reply_is_not_a_healthy_sample(self):
        with self.assertRaises(ValueError):
            adv.project(adv.COMMANDS['power'][1], 'ERR instrument busy')
