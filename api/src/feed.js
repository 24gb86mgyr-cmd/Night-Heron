// Pulls the ticker feed shared by the firmware prototype.
// Shape: { "d": [ { "s": "NVDA", "p": 182.44, "c": 1.23 }, ... ] }

export const FEED_URL =
  process.env.FEED_URL ||
  'https://micro-ticker-flow.base44.app/functions/deviceFeed?key=c2dfea61f4354530a0d523eee374147d57608afd';

const TIMEOUT_MS = Number(process.env.FEED_TIMEOUT_MS || 8000);

function num(value, fallback = 0) {
  const n = typeof value === 'number' ? value : Number.parseFloat(value);
  return Number.isFinite(n) ? n : fallback;
}

/** Fetch and normalise the feed. Throws on transport or payload failure. */
export async function fetchQuotes() {
  const controller = new AbortController();
  const timer = setTimeout(() => controller.abort(), TIMEOUT_MS);
  try {
    const res = await fetch(FEED_URL, {
      signal: controller.signal,
      headers: { accept: 'application/json' },
    });
    if (!res.ok) throw new Error(`feed responded ${res.status}`);

    const body = await res.json();
    const rows = Array.isArray(body) ? body : Array.isArray(body?.d) ? body.d : null;
    if (!rows) throw new Error('unexpected feed payload');

    return rows
      .map((row) => ({
        sym: String(row?.s ?? '').trim().toUpperCase().slice(0, 8),
        price: num(row?.p),
        changePct: num(row?.c),
      }))
      .filter((q) => q.sym && q.price > 0);
  } finally {
    clearTimeout(timer);
  }
}
