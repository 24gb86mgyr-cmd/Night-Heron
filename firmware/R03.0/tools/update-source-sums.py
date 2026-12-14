"""Refresh SOURCE-SHA256SUMS for every git-tracked file under firmware/R03.0.

Existing entries keep their order (the file is append-only history), changed
files are re-hashed in place, newly tracked files are appended, and files no
longer tracked are dropped. Stage new files with `git add` before running.
`--check` exits non-zero if the manifest is stale instead of rewriting it.
"""
from pathlib import Path
import hashlib
import subprocess
import sys

root = Path(__file__).resolve().parents[1]
manifest = root / 'SOURCE-SHA256SUMS'
tracked = subprocess.run(['git', 'ls-files', '-z'], cwd=root, check=True,
                         capture_output=True).stdout.decode().split('\0')
tracked = [p for p in tracked if p and p != manifest.name]
tracked_set = set(tracked)

order = []
for line in manifest.read_text().splitlines():
    if len(line) > 66 and line[64:66] == '  ':
        name = line[66:]
        if name in tracked_set and name not in order:
            order.append(name)
order += [p for p in tracked if p not in order]


def digest(p):
    return hashlib.sha256((root / p).read_bytes()).hexdigest()


text = ''.join(f'{digest(p)}  {p}\n' for p in order)
if '--check' in sys.argv:
    if manifest.read_text() != text:
        sys.exit('SOURCE-SHA256SUMS is stale: run tools/update-source-sums.py')
    print(f'SOURCE-SHA256SUMS current ({len(order)} files)')
else:
    manifest.write_text(text)
    print(f'SOURCE-SHA256SUMS written ({len(order)} files)')
