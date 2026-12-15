"""Mirror src/CommandDictionary.h into lab/sync/dictionary.{json,js}.

The firmware header is the single source of truth. Run with --check in CI to
fail when the Lab copy has drifted from the header.
"""
from pathlib import Path
import json
import re
import sys

root = Path(__file__).resolve().parents[1]
header = (root / 'src/CommandDictionary.h').read_text()
start = header.index('dictionary[]={')
body = header[start:header.index('};', start)]
entry = r'\{"((?:[^"\\]|\\.)*)","((?:[^"\\]|\\.)*)","((?:[^"\\]|\\.)*)"\}'
rows = [dict(name=a, alias=b, detail=c) for a, b, c in re.findall(entry, body)]
assert rows, 'no dictionary entries parsed'
names = [r['name'] for r in rows]
assert len(names) == len(set(names)), 'duplicate dictionary names'
aliases = [r['alias'] for r in rows if r['alias']]
assert len(aliases) == len(set(aliases)), 'duplicate dictionary aliases'

text = json.dumps(rows, indent=2)
outputs = {
    root / 'lab/sync/dictionary.json': text + '\n',
    root / 'lab/sync/dictionary.js': 'const DICTIONARY=' + text + ';\n',
}
for path, value in outputs.items():
    if '--check' in sys.argv:
        assert path.read_text() == value, f'{path} differs from src/CommandDictionary.h'
    else:
        path.write_text(value)
print(f'dictionary: {len(rows)} entries', 'checked' if '--check' in sys.argv else 'written')
