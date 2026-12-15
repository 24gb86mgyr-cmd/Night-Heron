"""Browser test for zigbee-thread.html against a LABELED MOCK of the Cardputer + C5.

The mock reproduces the firmware's wire behaviour exactly where the page depends
on it: UsbReply framing (body with CRLF, then "NH> " and no extra newline),
C5 RESULT summaries and 1400-byte pages ("| " prefix, one appended newline,
"| " inserted before retained lines starting with "NH> "), NH-MESH header
records, job tokens in lowercase and BUSY replies. Records are fixtures for
this test only; the page itself never ships fixtures.
"""
from http.server import ThreadingHTTPServer, SimpleHTTPRequestHandler
from pathlib import Path
import functools, json, os, tempfile, threading
from playwright.sync_api import sync_playwright

root = Path(__file__).resolve().parent


class Quiet(SimpleHTTPRequestHandler):
    def log_message(self, *args):
        pass


srv = ThreadingHTTPServer(('127.0.0.1', 0), functools.partial(Quiet, directory=str(root)))
threading.Thread(target=srv.serve_forever, daemon=True).start()

MOCK = r'''(() => {
 const enc = new TextEncoder(); let ctrl;
 window.sent = [];
 const M = window.meshMock = {profile: 'zigbee', boot: '9f3a12bc', seq: 0, up: 5000, ctr: 0, jobs: {}, nextJob: 1, permit: 0,
   keyPresent: true, supersedeNext: false, busyStarts: 0, rebootBeforePoll: false, cardOpen: true, confirmAfterPolls: 2, pendingOp: null, pendingPolls: 0};
 const proto = () => M.profile === 'zigbee' ? 'zb' : M.profile === 'thread' ? 'th' : 'none';
 function hdr(op, ok = true, code = 'OK', detail) { M.seq++; M.up += 120; const h = {v: 1, t: 'hdr', op, ok, code, boot: M.boot, seq: M.seq, up: M.up, fw: 'v8.0.0-mesh-' + M.profile, profile: M.profile}; if (detail) h.detail = detail; return h; }
 function dev(i) { return {t: 'zb.dev', ieee: '0x00124b00010203' + (16 + i).toString(16), short: '0x' + (0x1a20 + i).toString(16), cap: '0x8e', type: 'zr', state: 'joined', src: 'annce', seen_age: 1200 + i, eps: '1,242', interviewed: true,
   model: i === 3 ? '<img src=x onerror=window.xss=1>' : 'lamp-model-' + i, manuf: 'NH bench fixture manufacturer ' + i}; }
 function c5(cmd) {
  const a = cmd.split(' ');
  if (proto() === 'none' && cmd !== 'MESH CAPS' && cmd !== 'MESH STATUS') return [hdr(a[1].toLowerCase(), false, 'UNSUPPORTED', 'no 802.15.4 engine in this image')];
  if (cmd === 'MESH CAPS') return [hdr('caps'), {t: 'caps', schema: 1, profile: M.profile, fw: 'v8.0.0-mesh-' + M.profile, boot: M.boot, proto: proto(),
    features: proto() === 'zb' ? 'zb.scan zb.energy zb.interview zb.read zb.nbr zb.form zb.permit zb.onoff' : proto() === 'th' ? 'th.scan th.energy th.ping' : 'wifi.scan24 wifi.scan5', auth: 'hmac-sha256-64', key: true, ctr: M.ctr, limits: 'cmd=115 line=512 frame=65536 page=8 jobs=6', future_field: 'ignored'}];
  if (cmd === 'MESH STATUS') { const r = [hdr('status'), {t: 'status', gov: 'READY', owner: 'NONE', admits: 3, denials: 0, heap: 151000, heap_min: 140000, heap_blk: 90000, psram: 8000000, reset: 1},
    {t: 'wifi', up: true, ip: '10.0.0.92', rssi: -51, ch: 6, reconnects: 0, reason: 0, coex: true}];
    if (proto() === 'zb') r.push({t: 'zb.state', stack: 'ready', role: 'zc', net: 'formed', ch: 15, pan: '0x1a2b', xpan: '0x0011223344556677', short: '0x0000', ieee: '0x60555ffffe000001', permit: M.permit, devices: 9, reports: 0});
    return r; }
  if (a[1] === 'START') { const id = M.nextJob++; M.jobs[id] = {op: a[2].toLowerCase() + '.' + a[3].toLowerCase(), polls: 0};
    return [hdr('start'), {t: 'job', job: M.boot + '-' + id, op: M.jobs[id].op, state: 'running', code: 'OK', records: 0, pages: 0, age: 2, mut: false}]; }
  if (a[1] === 'POLL' || a[1] === 'PAGE') {
    const [b, id] = a[2].split('-'); if (b.toLowerCase() !== M.boot) return [hdr(a[1].toLowerCase(), false, 'INVALID', 'stale job token from a previous boot')];
    const j = M.jobs[+id]; if (!j) return [hdr(a[1].toLowerCase(), false, 'INVALID', 'unknown or expired job')];
    if (a[1] === 'POLL') j.polls++;
    const done = j.polls >= 2, rec = {t: 'job', job: M.boot + '-' + id, op: j.op, state: done ? 'done' : 'running', code: 'OK', detail: done ? '2 beacon(s)' : '', records: done ? 2 : 0, pages: done ? 1 : 0, age: 1500, mut: false};
    if (a[1] === 'POLL') return [hdr('poll'), rec];
    return [hdr('page'), rec, {t: 'zb.net', src: 'active', ch: 15, pan: '0x1a2b', xpan: '0x0011223344556677', lqi: 200, rssi: -61, permit: false},
      {t: 'zb.net', src: 'active', ch: 25, pan: '0xbeef', xpan: '0x1111111111111111', lqi: 90, rssi: -88, permit: true}, {t: 'page', page: 1, pages: 1, total: 2}];
  }
  if (cmd.startsWith('MESH ZB DEVICES')) { const page = +(a[3] || 1), all = Array.from({length: 9}, (_, i) => dev(i)), rows = all.slice((page - 1) * 8, page * 8);
    return [hdr('list'), ...rows, {t: 'page', page, pages: 2, total: 9}]; }
  return [hdr('?', false, 'INVALID', 'mock: unhandled ' + cmd)];
 }
 // Cardputer C5 client state
 let last = '', text = '', started = 0, polls = 0;
 function c5Result(page) {
  if (!started) return 'NO REQUEST';
  let status = polls++ < 1 ? 'BUSY / WAITING FRAME' : 'FRAME COMPLETE', shownLast = last;
  if (status === 'FRAME COMPLETE' && M.supersedeNext && page === 0) { M.supersedeNext = false; shownLast = last === 'MESH CAPS' ? 'MESH STATUS' : 'MESH CAPS'; }
  let out = shownLast + ': ' + status + ' (42 ms)\n';
  if (status !== 'FRAME COMPLETE') return out;
  const used = text.length, offset = page * 1400;
  out += 'Page ' + (page + 1) + '/3; ' + used + ' retained bytes\n';
  if (offset < used) { const limit = Math.min(used, offset + 1400); out += '| ';
    for (let i = offset; i < limit; i++) { out += text[i]; if (text[i] === '\n' && i + 4 < limit && text.startsWith('NH> ', i + 1)) out += '| '; }
    out += '\n'; }
  return out;
 }
 function cardputer(cmd) {
  if (cmd === 'VERSION') return 'Night Heron ADV R03.6.0 PHOSPHOR MESH / CLI4\n';
  if (cmd === 'ZT KEY STATUS') return M.keyPresent ? 'ZT_KEY=PRESENT FINGERPRINT=3A9C55E1\n' : 'ZT_KEY=ABSENT\n';
  if (cmd.startsWith('ZT DO ')) {  // firmware: shown on the open card; ENTER there signs and sends
   if (!M.keyPresent) return 'ERR no key: USB ZT KEY SET <64 hex>\n';
   if (!M.cardOpen) return 'ERR open the ZIGBEE/THREAD card on the Cardputer (M, ENTER), then retry\n';
   M.pendingOp = cmd.slice(6); M.pendingPolls = 0;
   return 'ZT DO PENDING: press ENTER on the Cardputer within 30 s (ESC cancels)\n';
  }
  if (cmd.startsWith('C5 MESH ')) {
   if (M.busyStarts > 0) { M.busyStarts--; return 'BUSY C5; use C5 RESULT\n'; }
   last = cmd.slice(3); if (M.rebootBeforePoll && last.startsWith('MESH POLL')) { M.rebootBeforePoll = false; M.boot = '00c0ffee'; }
   text = c5(last).map(r => JSON.stringify(r)).join('\n') + '\n'; started++; polls = 0;
   return 'C5 request started; poll C5 RESULT\n';
  }
  const m = cmd.match(/^C5 RESULT(?: ([23]))?$/);
  if (m && M.pendingOp && !m[1] && ++M.pendingPolls > M.confirmAfterPolls) {  // operator pressed ENTER
   const op = M.pendingOp; M.pendingOp = null; M.ctr++; last = 'MESH X ' + M.ctr + ' 0123456789ABCDEF ' + op;
   if (op.startsWith('ZB PERMIT ')) M.permit = +op.split(' ')[2];
   text = [hdr('x'), {t: 'zb.permit', seconds: M.permit}].map(r => JSON.stringify(r)).join('\n') + '\n'; started++; polls = 0;
  }
  if (m) return c5Result(m[1] ? +m[1] - 1 : 0);
  return 'Unknown command\n';
 }
 const port = {async open() { this.readable = new ReadableStream({start(c) { ctrl = c; }});
  this.writable = new WritableStream({write(chunk) { const wire = new TextDecoder().decode(chunk); window.sent.push(wire);
   const body = cardputer(wire.trim().replace(/^LOCAL /, ''));
   const data = body.replaceAll('\n', '\r\n') + 'NH> ';  // UsbReply: body, then the prompt
   // deliver in uneven USB-sized fragments
   let i = 0, n = 0; const step = () => { if (i >= data.length) return; const k = [7, 64, 3, 200][n++ % 4]; ctrl.enqueue(enc.encode(data.slice(i, i + k))); i += k; setTimeout(step, 1); }; step(); }}); },
  async close() {}};
 Object.defineProperty(navigator, 'serial', {value: {requestPort: async () => port}, configurable: true});
})();'''

with sync_playwright() as p:
    browser = p.chromium.launch(executable_path='/usr/bin/chromium', headless=True, args=['--no-sandbox'])
    page = browser.new_page(viewport={'width': 1280, 'height': 1000}, accept_downloads=True)
    errors = []
    page.on('pageerror', lambda e: errors.append(str(e)))
    dialogs = []
    page.on('dialog', lambda d: (dialogs.append(d.message), d.accept()))
    page.add_init_script(MOCK)
    page.goto(f'http://127.0.0.1:{srv.server_port}/zigbee-thread.html')
    wait = lambda js: page.wait_for_function(js, timeout=20000)

    assert page.locator('#mesh-state').inner_text() == 'NO USB'
    page.locator('#connect').click()
    wait("document.querySelector('#mesh-state').textContent==='ATTACHED'")
    assert 'zigbee' in page.locator('#identity').inner_text() and 'PROVISIONED' in page.locator('#identity').inner_text()
    assert 'formed' in page.locator('#network').inner_text() and '0x1a2b' in page.locator('#network').inner_text()
    wait("document.querySelector('#key-line').textContent.includes('3A9C55E1')")
    sent = page.evaluate('window.sent')
    assert 'LOCAL C5 MESH CAPS\n' in sent and 'LOCAL C5 MESH STATUS\n' in sent and 'LOCAL ZT KEY STATUS\n' in sent

    # Read-only scan job: lowercase token from the C5 is uppercased, polled, paged.
    page.locator('#scan-btn').click()
    wait("document.querySelector('#job-line').textContent.includes('done')")
    sent = page.evaluate('window.sent')
    assert 'LOCAL C5 MESH START ZB SCAN\n' in sent and 'LOCAL C5 MESH POLL 9F3A12BC-1\n' in sent and 'LOCAL C5 MESH PAGE 9F3A12BC-1 1\n' in sent
    wait("document.querySelector('#records').textContent.includes('0xbeef')")
    assert page.locator('#records tbody tr').count() == 2

    # Inventory page larger than 1400 bytes: three C5 RESULT pages stitched back into valid JSON lines.
    page.locator('[data-list="MESH ZB DEVICES"]').click()
    wait("document.querySelector('#page-line').textContent.includes('page 1/2')")
    sent = page.evaluate('window.sent')
    assert 'LOCAL C5 RESULT 2\n' in sent, 'expected multi-page C5 RESULT'
    assert page.locator('#records tbody tr').count() == 8
    assert '<img src=x onerror=window.xss=1>' in page.locator('#records').inner_text()
    assert page.locator('#records img').count() == 0 and not page.evaluate('window.xss')
    page.locator('#next-page').click()
    wait("document.querySelector('#page-line').textContent.includes('page 2/2')")
    assert page.locator('#records tbody tr').count() == 1

    # A result replaced by another Cardputer request is repeated for reads.
    page.evaluate('window.meshMock.supersedeNext=true')
    page.locator('#status-btn').click()
    wait("document.querySelector('#log').textContent.includes('superseded by MESH CAPS; repeating MESH STATUS')")
    wait("document.querySelector('#link-status').textContent.includes('complete')")

    # BUSY start replies are retried.
    page.evaluate('window.meshMock.busyStarts=2')
    page.locator('#caps-btn').click()
    wait("document.querySelector('#link-status').textContent.includes('Reading SENTINEL complete')")

    # Authorized operation: invalid input sends nothing; valid input is confirmed, then signed by the Cardputer.
    before = page.evaluate('window.sent.length')
    page.locator('#op-permit').fill('900')
    page.locator('[data-op="permit"]').click()
    assert page.evaluate('window.sent.length') == before and not dialogs
    page.locator('#op-permit').fill('60')
    page.locator('[data-op="permit"]').click()
    wait("document.querySelector('#job-line').textContent.includes('ZB PERMIT 60')")
    assert dialogs and 'ZB PERMIT 60' in dialogs[-1] and 'press ENTER' in dialogs[-1]
    sent = page.evaluate('window.sent')
    assert 'LOCAL ZT DO ZB PERMIT 60\n' in sent
    assert not any(s.startswith('LOCAL C5 MESH X') for s in sent), 'the page must never build MESH X itself'
    wait("document.querySelector('#network').textContent.includes('60 s')")
    # Card not open on the Cardputer: refused, nothing signed.
    page.evaluate('window.meshMock.cardOpen=false')
    page.locator('[data-op="close"]').click()
    wait("document.querySelector('#link-status').textContent.includes('open the ZIGBEE/THREAD card')")
    page.evaluate('window.meshMock.cardOpen=true')

    # Export: observations keyed by boot/seq, wall-clock receipt time, no key material.
    with page.expect_download() as dl:
        page.locator('#export-btn').click()
    doc = json.loads(Path(dl.value.path()).read_text())
    assert doc['schema'] == 'NH-MESH-OBS-1' and len(doc['observations']) >= 8
    keys = {(o['boot'], o['seq']) for o in doc['observations']}
    assert len(keys) == len(doc['observations'])
    assert all(o['received'].endswith('Z') and isinstance(o['up_ms'], int) for o in doc['observations'])
    blob = json.dumps(doc).lower()
    assert 'fingerprint' not in blob and 'mesh key' not in blob

    # C5 reboot mid-job: the stale token is rejected and reported, not hidden.
    page.evaluate('window.meshMock.rebootBeforePoll=true')
    page.locator('#scan-btn').click()
    wait("document.querySelector('#link-status').textContent.includes('stale job token')")
    assert 'boot changed' in page.locator('#log').inner_text()
    wait("document.querySelector('#job-line').textContent.includes('ended: INVALID')")

    # WEXP image: UNSUPPORTED state, radio controls disabled.
    page.evaluate("window.meshMock.profile='wexp'")
    page.locator('#caps-btn').click()
    wait("document.querySelector('#mesh-state').textContent==='UNSUPPORTED'")
    assert page.locator('#scan-btn').is_disabled() and page.locator('[data-op="permit"]').is_disabled()
    assert page.locator('#network').inner_text().strip() == '', 'Zigbee state from the previous image must not be shown'
    assert 'profile changed zigbee -> wexp' in page.locator('#log').inner_text()

    page.screenshot(path=str(Path(os.environ.get('NH_PREVIEW_DIR', tempfile.gettempdir())) / 'Night-Heron-Lab-Mesh-Mock.png'), full_page=True)
    page.locator('#disconnect').click()
    wait("document.querySelector('#mesh-state').textContent==='NO USB'")
    assert not errors, errors
    browser.close()
srv.shutdown()
print('PASS: mesh page handshake, caps/status, lowercase job token polling, paged job results, 3-page C5 RESULT reassembly, '
      'markup in device strings inert, superseded-result retry, BUSY retry, input validation, signed op only after Cardputer ENTER (ZT DO), refused with card closed, '
      'observation export keyed by boot/seq, stale token after reboot, WEXP unsupported; no JavaScript errors.')
