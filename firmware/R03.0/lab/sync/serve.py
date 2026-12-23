#!/usr/bin/env python3
"""Serve the Lab to this Mac only, and give its FLASH page the two things a web page cannot reach by itself:

  /lab/builds.json, /lab/builds/ID.bin   the builds build-only.sh archived in releases/
  /lab/saved.json,  /lab/saved/ID.bin    copies of the app that was on the board, in ~/NightHeron-Recovery
  POST /lab/saved                        store such a copy where update-app.sh --restore also finds it

Loopback only, no other site may use it, nothing here talks to the board or to the internet.
Usage: python3 serve.py [port]
"""
from datetime import datetime
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import functools
import hashlib
import json
import os
import re
import sys

HERE = Path(__file__).resolve().parent
RELEASES = Path(os.environ.get('NH_RELEASES', HERE.parents[1] / 'releases'))
SAVED = Path(os.environ.get('NH_RECOVERY', Path.home() / 'NightHeron-Recovery')) / 'installed-backups'
BUILD = 'NightHeron-ADV-Unified-R03.0-Sync.bin'
COPY = 'installed-app.bin'
LIMIT = 0x400000
ID = r'[0-9]{8}-[0-9]{6}(?:-[0-9]+)?'


def listing(folder, name):
    """Newest first. Only archives whose own SHA256SUMS names the file; the page checks the bytes against it."""
    out = []
    for f in sorted(folder.glob('*/' + name), reverse=True)[:12]:
        if not re.fullmatch(ID, f.parent.name):
            continue
        try:
            rows = [l.split() for l in (f.parent / 'SHA256SUMS').read_text().splitlines()]
            sha = next(r[0].lower() for r in rows if len(r) == 2 and r[1] == name)
            info = {}
            for extra in ('BUILD-INFO.txt', 'INFO.txt'):
                if (f.parent / extra).exists():
                    for line in (f.parent / extra).read_text(errors='replace').splitlines():
                        key, _, value = line.partition(':')
                        info.setdefault(key.strip(), value.strip())
            commit = info.get('commit', '')
            out.append({'id': f.parent.name, 'sha': sha, 'size': f.stat().st_size,
                        'commit': commit[:7] if re.fullmatch('[0-9a-f]{40}', commit) else '',
                        'branch': info.get('branch', '')[:60], 'name': info.get('app', '')[:80]})
        except (OSError, StopIteration):
            continue
    return out


def store(data, sha, name):
    if not 24 < len(data) <= LIMIT or data[0] != 0xE9 or hashlib.sha256(data).hexdigest() != sha:
        raise ValueError('not an application image, or damaged on the way')
    for old in listing(SAVED, COPY):
        if old['sha'] == sha:
            return old['id']
    SAVED.mkdir(mode=0o700, parents=True, exist_ok=True)
    now = datetime.now()
    for n in range(100):
        folder = SAVED / (now.strftime('%Y%m%d-%H%M%S') + (f'-{n}' if n else ''))
        try:
            folder.mkdir(mode=0o700)
            break
        except FileExistsError:
            continue
    (folder / COPY).write_bytes(data)
    (folder / 'SHA256SUMS').write_text(f'{sha}  {COPY}\n')
    (folder / 'INFO.txt').write_text(f'saved: {now:%Y-%m-%d %H:%M:%S}\nby: Night Heron Lab\napp: {name}\naddress: 0x10000\nlength: {len(data)} bytes\nsha256: {sha}\n')
    return folder.name


class Lab(SimpleHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def end_headers(self):
        self.send_header('Cache-Control', 'no-store')
        self.send_header('X-Content-Type-Options', 'nosniff')
        super().end_headers()

    def trusted(self):
        """This page, on this Mac. A build can hold the Wi-Fi password it was compiled with."""
        port = self.server.server_port
        return (self.headers.get('Host') in (f'127.0.0.1:{port}', f'localhost:{port}')
                and self.headers.get('Sec-Fetch-Site', 'same-origin') in ('same-origin', 'none'))

    def answer(self, status, body, kind='application/json'):
        data = body if isinstance(body, bytes) else json.dumps(body).encode()
        self.send_response(status)
        self.send_header('Content-Type', kind)
        self.send_header('Content-Length', str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def do_GET(self):
        path = self.path.split('?')[0]
        if not path.startswith('/lab/'):
            return super().do_GET()
        if not self.trusted():
            return self.answer(403, {'error': 'this Mac only'})
        for word, folder, name in (('builds', RELEASES, BUILD), ('saved', SAVED, COPY)):
            if path == f'/lab/{word}.json':
                return self.answer(200, listing(folder, name))
            m = re.fullmatch(rf'/lab/{word}/({ID})\.bin', path)
            if m and (folder / m[1] / name).is_file():
                return self.answer(200, (folder / m[1] / name).read_bytes(), 'application/octet-stream')
        self.answer(404, {'error': 'not found'})

    def do_POST(self):
        port = self.server.server_port
        if (self.path != '/lab/saved' or not self.trusted()
                or self.headers.get('Origin') not in (f'http://127.0.0.1:{port}', f'http://localhost:{port}')):
            return self.answer(403, {'error': 'refused'})
        try:
            size = int(self.headers.get('Content-Length', '0'))
            if not 0 < size <= LIMIT:
                raise ValueError('wrong size')
            name = re.sub(r'[^\w ./-]', '', self.headers.get('X-NH-App', ''))[:80]
            self.answer(200, {'id': store(self.rfile.read(size), self.headers.get('X-NH-SHA256', ''), name)})
        except (ValueError, OSError) as e:
            self.close_connection = True
            self.answer(400, {'error': str(e)})


def server(port):
    return ThreadingHTTPServer(('127.0.0.1', port), functools.partial(Lab, directory=str(HERE)))


if __name__ == '__main__':
    try:
        server(int(sys.argv[1]) if len(sys.argv) > 1 else 8765).serve_forever()
    except KeyboardInterrupt:
        pass
