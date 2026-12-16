"""Imports CENTINEL v8 signed telemetry into CHRONICLE.

The SENTINEL repository's nexus/receiver.py stays the only process that
listens on UDP 5515, verifies NH8T HMACs and acknowledges the C5. NEXUS only
reads its SQLite journal (read-only URI) and copies verified samples into
CHRONICLE, keyed by (source, boot, sequence). Stopping NEXUS never affects the
receiver or the C5.
"""
from __future__ import annotations

import json
import sqlite3

from .chronicle import Chronicle

CURSOR = "centinel-receiver"


def ingest(chronicle: Chronicle, receiver_db: str, source: str = "centinel", limit: int = 500, admit=lambda:True) -> int:
    try:
        src = sqlite3.connect(f"file:{receiver_db}?mode=ro", uri=True, timeout=2)
    except sqlite3.OperationalError:
        return 0
    try:
        start = chronicle.cursor(CURSOR)
        rows = src.execute("SELECT rowid,boot,seq,received,sample FROM telemetry WHERE rowid>? ORDER BY rowid LIMIT ?",
                           (start, limit)).fetchall()
    except sqlite3.OperationalError:
        return 0  # receiver has not created its table yet
    finally:
        src.close()
    added = 0
    initial=start
    for rowid, boot, seq, received, sample in rows:
        if not admit():break
        try:
            data = json.loads(sample)
        except ValueError:
            data = {"unparsed": True}
        added += chronicle.add_telemetry(source, str(boot), int(seq), float(received), data)
        start = rowid
    if start!=initial:
        chronicle.set_cursor(CURSOR, start)
    return added
