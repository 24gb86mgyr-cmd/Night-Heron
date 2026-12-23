"""Read-only continuity evidence for configured NH-MESH nodes."""
from collections import deque
from itertools import chain

DAY = 86400
LIMIT = 8192


def history(db, name, ttl, now):
    """One bounded read per table. Never select payloads, addresses or diagnostics."""
    start = now - DAY
    params = (name, start, now, LIMIT + 1)
    latest = db.execute(
        "SELECT received_at FROM observations WHERE source=? AND op='status' "
        "ORDER BY id DESC LIMIT 1", (name,)).fetchone()
    status = db.execute(
        "SELECT received_at, boot_id, ok FROM observations "
        "WHERE source=? AND received_at BETWEEN ? AND ? AND op='status' "
        "ORDER BY received_at DESC,id DESC LIMIT ?", params).fetchall()
    errors = db.execute(
        "SELECT at, NULL, 0 FROM transport_events "
        "WHERE source=? AND at BETWEEN ? AND ? AND command IN ('MESH CAPS','MESH STATUS') "
        "ORDER BY at DESC,id DESC LIMIT ?", params).fetchall()
    truncated = max(len(status), len(errors)) > LIMIT
    # A failure wins a timestamp tie. Do not join events across omitted rows.
    cutoff = max([start] + [rows[LIMIT][0] for rows in (status, errors) if len(rows) > LIMIT])
    events = sorted(chain(status[:LIMIT], errors[:LIMIT]), key=lambda x: (x[0], not x[2]))
    bins = [0] * 96
    recent = deque(maxlen=6)
    last = failed = boot = None
    samples = failures = changes = recoveries = gaps = 0
    uncertain = latest is not None and latest[0] > now + 5
    for at, current, ok in events:
        if truncated and at <= cutoff:
            continue
        i = min(95, int((at - start) / 900))
        if not ok:
            bins[i] |= 2
            failures += 1
            if failed is None:
                recent.append([at, "Poll failed"])
                failed = at
            continue
        bins[i] |= 1
        samples += 1
        if last is not None and at - last > ttl:
            gaps += 1
            recent.append([at, f"Status gap {round(at-last)} s"])
        if boot is not None and current != boot:
            changes += 1
            bins[i] |= 4
            recent.append([at, "Boot ID changed"])
        if failed is not None and at > failed:
            recoveries += 1
            recent.append([at, "Status recovered"])
            failed = None
        last, boot = at, current
    return dict(samples=samples, failures=failures, boot_changes=changes, gaps=gaps,
                recoveries=recoveries, last=last, failed_since=failed, recent=list(reversed(recent)),
                bins=bins, truncated=truncated, clock_uncertain=uncertain, ttl=ttl)


def project(cache, snapshot, now):
    """Use last-known history for evidence and current WATCHTOWER for freshness."""
    generated, rows = cache
    age = now - generated if generated is not None else None
    nodes = {}
    for name, row in rows.items():
        item = snapshot["nodes"].get(name, {}).get("channels", {}).get("mesh_tcp")
        latest = item["received_at"] if item else None
        if age is None or age < 0 or row["clock_uncertain"] or (item and item["freshness"] == "clock_uncertain"):
            state = "Check clock"
        elif age > 90 or not snapshot["ok"]:
            state = "Check NEXUS"
        elif row["failed_since"] is not None and (latest is None or latest <= row["failed_since"]):
            state = "Poll failed"
        elif not item:
            state = "Awaiting status"
        elif item["freshness"] != "fresh":
            state = "Stale"
        else:
            state = "Fresh status"
        nodes[name] = dict(row, state=state, age_s=item["age_s"] if item else None,
                           profile=item["data"].get("profile") if item else None)
    return dict(generated_at=generated, ok=snapshot["ok"], nodes=nodes)
