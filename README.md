# Squawk Box — momentum desk

A browser desk for the Cardputer ticker. `Prototype` is the original M5Stack
firmware; this repo now also ships a live web version of the same readout with a
real momentum engine behind it.

## What's here

| Path | What it is |
| --- | --- |
| `Prototype` | Original ESP32/Cardputer sketch (ticker list, scrolling, 15s refresh) |
| `api/` | Signal engine — polls the feed, computes dual-EMA velocity, fires confluence signals, runs the paper account |
| `web/` | Dashboard — device readout, momentum tiles, velocity chart, paper P&L, squawk log |

## Running it

Two processes. The dashboard proxies `/api` to the engine, so everything is
served from a single origin:

```bash
# terminal 1 — signal engine (no dependencies)
cd api && npm start          # http://localhost:8000

# terminal 2 — dashboard
cd web && npm install && npm run dev   # http://localhost:5173
```

Environment knobs on the engine: `FEED_URL`, `POLL_MS` (default 3000),
`CHOP_LIMIT` (default 2 bps). The dashboard reads `API_TARGET` (default
`http://127.0.0.1:8000`).

## How the signal works

1. Every poll, fast (4) and slow (12) EMAs of price give a **velocity** in basis
   points: `(fast − slow) / slow × 10000`.
2. Velocity leaving the **chop band** (± the chop limit) arms the tape — BULL or
   BEAR BREAK.
3. A break that accelerates 20% further inside the 15s confirmation window fires
   **BULL RUSH / BEAR DUMP**, which opens a paper position.
4. Velocity settling back to 70% of the band ends the trend and closes the
   position.

The band is tunable from the desk; wider means fewer, cleaner signals.

## Keyboard

| Key | Action |
| --- | --- |
| `;` / `.` | Scroll the device readout one row |
| `,` / `/` | Page the readout |
| `r` | Refresh the desk |

## Feed

`api/src/feed.js` reads the `{ "d": [{ "s", "p", "c" }] }` endpoint used by the
firmware. Point `FEED_URL` at any endpoint with that shape.
