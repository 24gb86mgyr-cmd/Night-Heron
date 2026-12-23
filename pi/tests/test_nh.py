"""nh against invented Pis, on ADVian's own 23x5 screen, and inside a real SSH session of that size.
  python3 -m unittest discover -s pi/tests -v        (from the repository root; standard library only)"""
import base64
import contextlib
import hashlib
import importlib.machinery
import importlib.util
import io
import json
import os
import pty
import re
import select
import shutil
import socket
import struct
import subprocess
import sys
import tempfile
import termios
import fcntl
import threading
import time
import unittest
from http.server import BaseHTTPRequestHandler, HTTPServer
from pathlib import Path
from unittest import mock

SCRIPT = Path(__file__).resolve().parents[1] / 'nh'
SECRETS = ['192.0.2.77', '192.0.2.10', 'orangepi-kitchen', 'heron-user', 'HERON-HOME-5G', '02:00:5e:10:20:30', '42.000001', 'c5-porch']


def load():
    loader = importlib.machinery.SourceFileLoader('nh_under_test', str(SCRIPT))
    module = importlib.util.module_from_spec(importlib.util.spec_from_loader('nh_under_test', loader))
    sys.dont_write_bytecode = True
    loader.exec_module(module)
    return module


class Screen:
    """The five rows of firmware/R03.0/src/Advian.h: feed() copied rule by rule."""
    def __init__(self):
        self.rows, self.x, self.esc = [' ' * 23 for _ in range(5)], 0, 0

    def next(self):
        self.rows, self.x = self.rows[1:] + [' ' * 23], 0

    def feed(self, data):
        for c in data:
            if self.esc == 1:
                self.esc = 2 if c == 91 else 3 if c == 93 else 0
            elif self.esc == 2:
                self.esc = 0 if 64 <= c <= 126 else 2
            elif self.esc == 3:
                self.esc = 0 if c == 7 else 1 if c == 27 else 3
            elif c == 27:
                self.esc = 1
            elif c == 13:
                self.x = 0
            elif c == 10:
                self.next()
            elif c == 8:
                self.x = max(0, self.x - 1)
            elif 32 <= c != 127:
                if self.x >= 23:
                    self.next()
                self.rows[4] = self.rows[4][:self.x] + (chr(c) if c < 127 else '?') + self.rows[4][self.x + 1:]
                self.x += 1

    def text(self):
        return [r.rstrip() for r in self.rows]


KEY = base64.b64encode(b'\0\0\0\x0bssh-ed25519\0\0\0 ' + bytes(range(32))).decode()
PRINT = 'SHA256:' + base64.b64encode(hashlib.sha256(base64.b64decode(KEY)).digest()).decode().rstrip('=')


class Pi:
    """A Pi to look at: files under a temporary root, services, clock and NEXUS answers."""
    def __init__(self, nh):
        self.nh, self.root = nh, Path(tempfile.mkdtemp())
        self.units = {'ssh.service': ('loaded', 'active', 'enabled'), 'nh-sentinel-watch.service': ('loaded', 'active', 'enabled')}
        self.failed, self.sync, self.scan, self.free, self.locked = 0, 'yes', KEY, 5 << 30, False
        self.nexus = None
        w = self.write
        w('etc/armbian-release', 'BOARD_NAME="Orange Pi Zero 3W"\nVERSION=26.2.1\nARCH=arm64\n')
        w('etc/hostname', SECRETS[2])
        w('etc/ssh/sshd_config', 'Include /etc/ssh/sshd_config.d/*.conf\nPermitRootLogin no\n')
        w('etc/ssh/ssh_host_ed25519_key.pub', f'ssh-ed25519 {KEY} root@{SECRETS[2]}\n')
        w('proc/net/tcp', '  sl  local_address rem_address   st\n   0: 00000000:0016 00000000:0000 0A 0\n   1: 0100007F:2253 00000000:0000 0A 0\n')
        w('proc/net/wireless', 'Inter-| sta-|   Quality\n face | tus | link level noise\n wlan0: 0000   58.  -52.  -256        0\n')
        w('proc/meminfo', 'MemTotal:        5900000 kB\nMemAvailable:    4100000 kB\n')
        w('proc/uptime', '273600.12 900000.00\n')
        w('proc/loadavg', '0.42 0.30 0.20 1/200 999\n')
        w('sys/class/thermal/thermal_zone0/temp', '51234\n')
        w('sys/class/net/wlan0/operstate', 'up\n')
        w('sys/class/net/wlan0/address', SECRETS[5])
        w('dev/ttyACM0', '')
        self.watch()

    def write(self, name, data):
        f = self.root / name
        f.parent.mkdir(parents=True, exist_ok=True)
        f.write_text(data)

    def watch(self, state='ONLINE', seen=12, late=False, **more):
        stamp = lambda s: time.strftime('%Y-%m-%dT%H:%M:%S+00:00', time.gmtime(time.time() - s)) if s is not None else None
        d = dict(state=state, checked=stamp(1), last_ok=stamp(seen), error=None, rtt_ms=48.2 if state == 'ONLINE' else None, probes=500, passed=490, consecutive_misses=0 if state == 'ONLINE' else 2,
                 recoveries=2, window=120, window_passed=118, expires=time.monotonic() + (-5 if late else 40), radio_expires=time.monotonic() + 40,
                 radio=dict(band='5 GHz', channel=44, rssi_dbm=-56, nexus_reported='NOT_REPORTED'), ssid=SECRETS[4], host=SECRETS[0])
        d.update(more)
        self.write('run/nh-sentinel-watch/status.json', json.dumps(d))

    def run(self, *cmd):
        if cmd[:2] == ('systemctl', 'show'):
            return '\n\n'.join('Id={}\nLoadState={}\nActiveState={}\nUnitFileState={}'.format(x, *self.units.get(x, ('not-found', 'inactive', ''))) for x in cmd[cmd.index('--') + 1:]) + '\n'
        if cmd[:2] == ('systemctl', 'list-units'):
            return ''.join(f'x{i}.service loaded failed failed\n' for i in range(self.failed))
        if cmd[0] == 'timedatectl':
            return self.sync + '\n'
        if cmd[0] == 'ssh-keyscan':
            assert cmd[-1] == '127.0.0.1'
            return f'127.0.0.1 ssh-ed25519 {self.scan}\n' if self.scan else ''
        raise AssertionError(f'unexpected command {cmd}')

    def look(self, *words, **env):
        nh, real = self.nh, os.statvfs(self.root)
        fake = mock.Mock(f_bavail=self.free // 4096, f_frsize=4096, f_blocks=(29 << 30) // 4096, f_flag=os.ST_RDONLY if self.locked else 0)
        out = io.StringIO()
        clean = {k: v for k, v in os.environ.items() if not k.startswith('SSH_')}
        with mock.patch.multiple(nh, ROOT=self.root, run=self.run, nexus=lambda: self.nexus, banner=lambda port: self.scan != ''), \
                mock.patch.object(nh.os, 'statvfs', lambda p: fake), mock.patch.object(nh.platform, 'machine', lambda: 'aarch64'), \
                mock.patch.dict(os.environ, {**clean, 'COLUMNS': '23', 'LINES': '5', **env}, clear=True), contextlib.redirect_stdout(out):
            code = nh.main(list(words))
        assert real
        return code, out.getvalue().splitlines()


def seen(age, fresh=True, kind='mesh_tcp', ok=True):
    return {'service': 'nexus', 'ok': ok, 'workers': {'a': {'healthy': True}, 'b': {'healthy': True}},
            'nodes': {SECRETS[7]: {'channels': {kind: {'age_s': age, 'freshness': 'fresh' if fresh else 'stale', 'data': {'rtt_ms': 31}}}}}}


class Rows(unittest.TestCase):
    def setUp(self):
        self.nh = load()
        self.pi = Pi(self.nh)

    def tearDown(self):
        shutil.rmtree(self.pi.root)

    def fits(self, lines, rows=4):
        self.assertLessEqual(len(lines), rows)
        for l in lines:
            self.assertRegex(l, r'^[ -~]{0,22}$')
            self.assertFalse(l.endswith('..'), f'cut: {l}')
            for s in SECRETS:
                self.assertNotIn(s, l)

    def first(self, *words):
        code, lines = self.pi.look(*words)
        self.fits(lines)
        return code, lines

    def test_all_well(self):
        code, lines = self.first()
        self.assertEqual((code, lines), (0, ['OK C5 online 12s 48ms', 'OK Pi 51C, 5.0G free', 'OK SSH open', 'OK 15 checks, up 3d']))
        self.assertEqual(self.first('s')[1], lines)
        self.assertEqual(self.first('c'), (0, ['OK C5 online 12s 48ms', 'answers 118 of 120', 'ch 44, 5 GHz, -56', 'came back 2, miss 0']))
        self.assertEqual(self.first('p'), (0, ['51C, load 0.42, up 3d', 'RAM 3.9G of 5.6G', 'disk 5.0G of 29G', 'Wi-Fi -52, USB 1']))
        code, lines = self.pi.look('check')
        self.assertEqual((code, lines[0]), (0, '17 ok, 0 look, 0 bad'))
        self.fits(lines, 19)

    def test_c5(self):
        for watch, nexus, level, words in (
                (dict(state='DEGRADED', seen=45), None, 1, '?? C5 shaky, seen 45s'),
                (dict(state='UNREACHABLE', seen=560), None, 2, '!! C5 silent, seen 9m'),
                (dict(state='UNREACHABLE', seen=None), None, 2, '!! C5 never answered'),
                (dict(state='UNREACHABLE', seen=9e6), None, 2, '!! C5 silent, seen 99d'),
                (dict(state='DEGRADED', seen=None), None, 1, '?? C5 no answer yet'),
                (dict(state='STARTING', seen=None), None, 1, '?? C5 first look...'),
                (dict(late=True), None, 2, '!! C5 monitor stopped'),
                (dict(seen=99, rtt_ms=4321), None, 0, 'OK C5 online 99s 4.3s'),
                (None, seen(8), 0, 'OK C5 online 8s 31ms'),
                (None, seen(700, fresh=False), 2, '!! C5 silent, seen 11m'),       # NEXUS still says ok: true
                (dict(state='UNREACHABLE', seen=560), seen(8, kind='ble'), 0, 'OK C5 online 8s 31ms'),
                (None, {'service': 'nexus', 'ok': True, 'workers': {}, 'nodes': {}}, 1, '?? C5 not heard yet'),
                (None, None, 1, '?? C5 is not watched')):
            with self.subTest(words):
                shutil.rmtree(self.pi.root / 'run', ignore_errors=True)
                if watch:
                    self.pi.watch(**watch)
                self.pi.nexus = nexus
                code, lines = self.pi.look('c5')
                self.assertEqual((code, lines[0][:23]), (level, words))
                self.assertLessEqual(max(map(len, lines)), 23)
                self.assertLessEqual(len(lines), 4)

    def test_broken_snapshot(self):
        for junk in ('', '{', '[]', '{"state": 5, "expires": 9e99}', '{"state": "ONLINE"}'):
            self.pi.write('run/nh-sentinel-watch/status.json', junk)
            self.assertEqual(self.first('c5')[1][0], '?? C5 is not watched')

    def test_problems_show_on_the_first_page(self):
        def case(change, line, code):
            self.tearDown()
            self.pi = Pi(self.nh)
            change(self.pi)
            got, lines = self.first()
            self.assertIn(line, lines)
            self.assertEqual(got, code)
            self.assertEqual(self.pi.look('check')[0] >= 1, True)
        case(lambda p: setattr(p, 'free', 800 << 20), '?? Pi disk 0.8G left', 1)
        case(lambda p: setattr(p, 'free', 100 << 20), '!! Pi disk 0.1G left', 2)
        case(lambda p: setattr(p, 'locked', True), '!! Pi disk read-only', 2)
        case(lambda p: p.write('sys/class/thermal/thermal_zone0/temp', '82000'), '?? Pi is hot, 82C', 1)
        case(lambda p: setattr(p, 'sync', 'no'), '?? clock not in sync', 1)
        case(lambda p: setattr(p, 'failed', 1), '?? 1 service failed', 1)
        case(lambda p: (setattr(p, 'failed', 3), setattr(p, 'sync', 'no')), '?? 2 more: nh check', 1)
        case(lambda p: p.units.update({'night-heron-nexus.service': ('loaded', 'active', 'enabled')}) or setattr(p, 'nexus', seen(5)), '?? two C5 monitors run', 1)
        case(lambda p: p.units.update({'nh-sentinel-watch.service': ('loaded', 'inactive', 'disabled')}), '!! C5 monitor is off', 2)
        case(lambda p: p.units.update({'ssh.service': ('loaded', 'inactive', 'enabled')}) or p.write('proc/net/tcp', 'x\n'), '!! SSH is off', 2)
        case(lambda p: p.write('proc/net/tcp', 'x\n 0: 0100007F:0016 00000000:0000 0A 0\n'), '?? SSH this Pi only', 1)
        case(lambda p: p.write('etc/ssh/sshd_config.d/10.conf', 'PasswordAuthentication no\n'), '?? SSH keys only', 1)

    def test_ssh_settings_follow_sshd(self):
        p = self.pi
        p.write('etc/ssh/sshd_config', '# PasswordAuthentication no\nPasswordAuthentication yes\nPasswordAuthentication no\nPort 2222\nMatch User x\n PasswordAuthentication no\n')
        p.write('proc/net/tcp6', 'x\n 0: 00000000000000000000000000000000:08AE 0:0 0A 0\n')
        self.assertEqual(self.first()[1][2], 'OK SSH open')
        self.assertEqual(p.look('', SSH_CONNECTION='192.0.2.10 5 192.0.2.77 23')[1][2], '!! SSH is off')

    def test_key(self):
        code, lines = self.first('k')
        self.assertEqual((code, lines[0]), (0, 'OK ED25519, this Pi'))
        self.assertEqual(lines[1:], [PRINT[:20], PRINT[20:40], PRINT[40:]])
        code, lines = self.pi.look('key', SSH_CONNECTION='192.0.2.10 5 192.0.2.77 22')
        self.assertEqual((code, lines[0]), (1, '?? seen over SSH'))
        code, lines = self.pi.look('key', SSH_CONNECTION='192.0.2.10 5 192.0.2.77 22', LINES='40', COLUMNS='100')
        self.assertIn('It proves nothing unless this computer already knew the Pi', ' '.join(lines))
        other = base64.b64encode(b'\0\0\0\x0bssh-ed25519\0\0\0 ' + bytes(32)).decode()
        self.pi.scan = other
        code, lines = self.first('key')
        self.assertEqual((code, lines[0]), (2, '!! host key differs'))
        self.pi.scan = ''
        self.assertEqual(self.first('key')[1][0], '?? host key unproven')
        (self.pi.root / 'etc/ssh/ssh_host_ed25519_key.pub').unlink()
        self.assertEqual(self.first('key'), (2, ['!! no ED25519 host key']))

    def test_words(self):
        self.assertEqual(self.first('h')[0], 0)
        self.assertEqual(self.first('reboot')[0], 64)
        self.assertEqual(self.first('c5', 'x')[0], 64)

    def test_an_empty_machine(self):
        self.pi.root.joinpath('x').mkdir()
        for word in ('', 'c5', 'pi', 'key', 'check'):
            for d in ('etc', 'proc', 'sys', 'run', 'dev'):
                shutil.rmtree(self.pi.root / d, ignore_errors=True)
            self.pi.units, self.pi.scan = {}, ''
            self.fits(self.pi.look(word)[1], 25)

    def test_only_reads_and_only_here(self):
        source = SCRIPT.read_text()
        self.assertNotRegex(source, r"write_text|write_bytes|open\([^)]*['\"][wa]|unlink|mkdir|sudo |shell=True|os\.system")
        self.assertEqual(set(re.findall(r'\d+\.\d+\.\d+\.\d+', source)), {'127.0.0.1'})
        commands = set(re.findall(r"run\('([\w-]+)'(?:, '([\w-]+)')?", source))
        self.assertEqual(commands, {('systemctl', 'show'), ('systemctl', 'list-units'), ('timedatectl', 'show'), ('ssh-keyscan', '-T')})

    def test_nexus_over_http(self):
        body = json.dumps(seen(8)).encode()

        class H(BaseHTTPRequestHandler):
            def do_GET(self):
                self.send_response(200 if self.path == '/status' else 404)
                self.end_headers()
                self.wfile.write(body)

            def log_message(self, *a):
                pass
        s = HTTPServer(('127.0.0.1', 0), H)
        threading.Thread(target=s.serve_forever, daemon=True).start()
        with mock.patch.object(self.nh, 'NEXUS_PORT', s.server_port), mock.patch.dict(os.environ, http_proxy='http://192.0.2.1:1'):
            self.assertEqual(self.nh.nexus()['nodes'], seen(8)['nodes'])
        s.shutdown()
        with mock.patch.object(self.nh, 'NEXUS_PORT', 1):
            self.assertIsNone(self.nh.nexus())


SSHD = shutil.which('sshd') or ('/usr/sbin/sshd' if Path('/usr/sbin/sshd').exists() else None)


@unittest.skipUnless(SSHD and shutil.which('ssh') and shutil.which('ssh-keygen'), 'needs OpenSSH')
class InsideSSH(unittest.TestCase):
    """A real sshd, a real login shell, and a PTY as ADVian asks for it: dumb, 23 by 5."""
    def setUp(self):
        self.nh = load()
        self.pi = Pi(self.nh)
        t = self.tmp = Path(tempfile.mkdtemp())
        t.chmod(0o700)
        for name in ('host', 'user'):
            subprocess.run(['ssh-keygen', '-q', '-t', 'ed25519', '-N', '', '-f', t / name], check=True)
        shutil.copy(t / 'user.pub', t / 'keys')
        (t / 'keys').chmod(0o600)
        shutil.copy(t / 'host.pub', self.pi.root / 'etc/ssh/ssh_host_ed25519_key.pub')
        with socket.socket() as s:
            s.bind(('127.0.0.1', 0))
            self.port = s.getsockname()[1]
        self.pi.write('proc/net/tcp', f'x\n 0: 00000000:{self.port:04X} 00000000:0000 0A 0\n')
        (t / 'sshd').write_text(f'Port {self.port}\nListenAddress 127.0.0.1\nHostKey {t}/host\nAuthorizedKeysFile {t}/keys\nStrictModes no\nUsePAM no\nPidFile none\nPrintMotd no\nPrintLastLog no\nPermitRootLogin yes\n')
        # The script itself, looking at the invented Pi instead of this machine.
        (t / 'nh').write_text(f'#!{sys.executable}\nimport importlib.machinery as m, importlib.util as u, sys\nfrom pathlib import Path\nsys.dont_write_bytecode = True\nl = m.SourceFileLoader("nh", {str(SCRIPT)!r})\nn = u.module_from_spec(u.spec_from_loader("nh", l))\nl.exec_module(n)\nn.ROOT = Path({str(self.pi.root)!r})\nsys.exit(n.main(sys.argv[1:]))\n')
        (t / 'nh').chmod(0o755)
        if os.geteuid() == 0:
            Path('/run/sshd').mkdir(exist_ok=True)
        self.sshd = subprocess.Popen([SSHD, '-D', '-e', '-f', t / 'sshd'], stderr=subprocess.DEVNULL)
        for _ in range(100):
            if self.nh.banner(self.port):
                break
            time.sleep(.05)
        self.screen = Screen()
        pid, self.tty = pty.fork()
        if pid == 0:
            fcntl.ioctl(0, termios.TIOCSWINSZ, struct.pack('HHHH', 5, 23, 0, 0))
            os.environ['TERM'] = 'dumb'
            os.execvp('ssh', ['ssh', '-tt', '-q', '-F', 'none', '-i', str(t / 'user'), '-o', 'StrictHostKeyChecking=no', '-o', f'UserKnownHostsFile={t}/known', '-p', str(self.port), '127.0.0.1', 'exec sh'])
        self.type("PS1='pi> '\r")
        self.type(f'PATH={t}:$PATH\r')

    def tearDown(self):
        os.close(self.tty)
        self.sshd.terminate()
        self.sshd.wait()
        shutil.rmtree(self.tmp)
        shutil.rmtree(self.pi.root)

    def type(self, s, until=('pi> ',), limit=20):
        os.write(self.tty, s.encode())
        got, end = b'', time.time() + limit
        while time.time() < end:
            if select.select([self.tty], [], [], .3)[0]:
                data = os.read(self.tty, 4096)
                got += data
                self.screen.feed(data)
            elif got.endswith(tuple(x.encode() for x in until)):
                return got
        raise AssertionError(f'no prompt after {s!r}: {got!r}')

    def test_on_the_small_screen(self):
        self.assertIn(b'5 23', self.type('stty size; echo $TERM\r'))
        raw = self.type('nh\r')
        self.assertNotIn(b'\x1b', raw)
        rows = self.screen.text()
        self.assertEqual(rows[0], 'OK C5 online ' + rows[0][13:])
        self.assertEqual([r[3:6] for r in rows[:3]] + [rows[4]], ['C5 ', 'Pi ', 'SSH', 'pi>'])
        self.type('nh k\r')
        rows = self.screen.text()
        want = subprocess.run(['ssh-keygen', '-lf', self.tmp / 'host.pub'], capture_output=True, text=True).stdout.split()[1]
        self.assertEqual(rows[0], '?? seen over SSH')
        self.assertEqual(''.join(rows[1:4]), want)
        self.assertEqual([len(r) for r in rows[1:4]], [20, 20, 10])
        self.type('nh ch\r', until=('ENTER more, q ends ',))
        rows = self.screen.text()
        self.assertRegex(rows[0], r'^\d+ ok, \d+ look, \d+ bad$')
        self.assertEqual(rows[4], 'ENTER more, q ends')
        before = rows
        self.type('\r', until=('ENTER more, q ends ',))
        self.assertNotEqual(self.screen.text()[0], before[0])
        self.type('q\r')
        # watch fills the five rows, keeps doing so, and lets go on Ctrl+C
        os.write(self.tty, b'nh w\r')
        end = time.time() + 9
        while time.time() < end:
            if select.select([self.tty], [], [], .3)[0]:
                self.screen.feed(os.read(self.tty, 4096))
        rows = self.screen.text()
        self.assertTrue(rows[0].startswith('OK C5 online') and rows[4].endswith('CTRL+C ends'), rows)
        self.type('\x03')



class Report(unittest.TestCase):
    def test_history_has_a_bounded_panel_view(self):
        nh = load()
        row = dict(state='Fresh status', age_s=4, samples=25, failures=1,
                   boot_changes=2, recoveries=1, truncated=True)
        with mock.patch.object(nh, 'read_nexus', return_value={'nodes': {'private': row}}) as fetch:
            level, lines = nh.show_history()
        fetch.assert_called_once_with('/api/atlas')
        self.assertEqual(level, nh.OK)
        self.assertEqual(lines, ['NEXUS 24H (PARTIAL)', 'Fresh 4s', 'OK 25 Fail 1', 'Boot 2 Back 1'])
        self.assertTrue(all(len(line) <= 22 for line in lines))

    def test_overlap_takes_precedence(self):
        nh = load()
        u = {name: {'ActiveState': 'active'} for name in (nh.WATCH, nh.NEXUS)}
        with mock.patch.multiple(nh, units=mock.Mock(return_value=u),
                                 heartbeat=mock.Mock(return_value=None),
                                 nexus=mock.Mock(return_value={'ok': True}),
                                 c5=mock.Mock(return_value=(nh.OK, 'C5 online 3s')),
                                 pi_line=mock.Mock(return_value=(nh.OK, 'Pi 51C, 5.0G free'))):
            level, lines = nh.show_report()
        self.assertEqual(level, nh.LOOK)
        self.assertIn('Two monitors are active.', lines[-1])

    def test_ask_sends_only_report_and_question_to_loopback(self):
        nh = load()
        with mock.patch.object(nh, 'show_report', return_value=(nh.OK, ['safe report'])), \
             mock.patch.object(nh.http.client, 'HTTPConnection') as connect:
            client = connect.return_value
            response = client.getresponse.return_value
            response.status = 200
            response.read.return_value = b'{"message":{"content":"Check history."}}'
            self.assertEqual(nh.ask('small:1b', 'What next?'),
                             (nh.OK, ['Ollama assessment', 'Check history.']))
            connect.assert_called_once_with('127.0.0.1', 11434, timeout=75)
            method, path, body, _ = client.request.call_args.args
            self.assertEqual((method, path), ('POST', '/api/chat'))
            request = json.loads(body)
            self.assertEqual(request['messages'][1]['content'], 'safe report\n\nQuestion: What next?')
            self.assertNotIn('tools', request)
            client.close.assert_called_once()


if __name__ == '__main__':
    unittest.main()
