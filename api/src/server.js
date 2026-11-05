import http from 'node:http';

import { Engine } from './engine.js';
import { fetchQuotes } from './feed.js';

const PORT = Number(process.env.PORT || 8000);
const POLL_MS = Number(process.env.POLL_MS || 3000);

const engine = new Engine({ pollMs: POLL_MS, chopLimit: Number(process.env.CHOP_LIMIT || 1.5) });

async function poll() {
  try {
    const rows = await fetchQuotes();
    engine.apply(rows);
    engine.noteFetch(true);
  } catch (err) {
    engine.noteFetch(false, err?.name === 'AbortError' ? 'feed timeout' : String(err?.message || err));
  } finally {
    setTimeout(poll, POLL_MS);
  }
}

function send(res, status, body) {
  const payload = JSON.stringify(body);
  res.writeHead(status, {
    'content-type': 'application/json; charset=utf-8',
    'cache-control': 'no-store',
    'access-control-allow-origin': '*',
  });
  res.end(payload);
}

async function readJson(req) {
  const chunks = [];
  let size = 0;
  for await (const chunk of req) {
    size += chunk.length;
    if (size > 64 * 1024) throw new Error('payload too large');
    chunks.push(chunk);
  }
  if (!chunks.length) return {};
  return JSON.parse(Buffer.concat(chunks).toString('utf8'));
}

const server = http.createServer(async (req, res) => {
  const url = new URL(req.url ?? '/', `http://${req.headers.host ?? 'localhost'}`);

  if (req.method === 'OPTIONS') {
    res.writeHead(204, {
      'access-control-allow-origin': '*',
      'access-control-allow-methods': 'GET,POST,OPTIONS',
      'access-control-allow-headers': 'content-type',
    });
    res.end();
    return;
  }

  try {
    if (url.pathname === '/api/health') {
      send(res, 200, { ok: true });
      return;
    }

    if (url.pathname === '/api/state' && req.method === 'GET') {
      send(res, 200, engine.snapshot());
      return;
    }

    if (url.pathname === '/api/settings' && req.method === 'POST') {
      const body = await readJson(req);
      send(res, 200, { settings: engine.updateSettings(body) });
      return;
    }

    send(res, 404, { error: 'not found' });
  } catch (err) {
    send(res, 400, { error: String(err?.message || err) });
  }
});

server.listen(PORT, '0.0.0.0', () => {
  console.log(`[squawkbox] api listening on 0.0.0.0:${PORT} · poll ${POLL_MS}ms`);
  poll();
});
