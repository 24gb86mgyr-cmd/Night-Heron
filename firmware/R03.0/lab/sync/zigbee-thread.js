// Night Heron / Zigbee-Thread instrument (NH-MESH v1 through the Cardputer).
//
// This page opens its own Web Serial session (only one page can hold the port)
// and speaks CLI4 exactly like app.js: VERSION handshake, "LOCAL <cmd>\n"
// framing, "NH> " terminator, and the C5 start-then-poll "C5 RESULT" pattern.
//
//   read-only:  LOCAL C5 MESH <...>  -> "C5 request started" -> C5 RESULT [2|3]
//   mutations:  LOCAL ZT DO <op>     -> shown on the open Zigbee/Thread card; only ENTER on
//                                       the Cardputer signs MESH X and sends it
//
// Every value rendered comes from records the C5 returned. Record values can
// contain radio-supplied text (Zigbee model strings, Thread names), so the page
// only ever writes them with textContent. The page never handles keys.
'use strict';
const $ = id => document.getElementById(id);
const delay = ms => new Promise(r => setTimeout(r, ms));
const stamp = () => new Date().toLocaleTimeString('en-US', {hour12: false});
const el = (tag, cls, text) => { const e = document.createElement(tag); if (cls) e.className = cls; if (text !== undefined) e.textContent = String(text); return e; };

// ---- grammar (mirrors src/MeshProtocol.h; the firmware stays authoritative) ----
const SHORT = '0X[0-9A-F]{1,4}', HEXL = '(?:0X)?[0-9A-F]{1,4}(?:,(?:0X)?[0-9A-F]{1,4}){0,7}', TOKEN = '[0-9A-F]{8}-\\d{1,10}', IP6 = '[0-9A-F:]{2,45}';
const READS = [
  '^MESH (?:CAPS|STATUS)$', '^MESH START (?:ZB|TH) (?:SCAN|ENERGY)$',
  `^MESH START ZB (?:INTERVIEW|NBR) ${SHORT}$`, `^MESH START ZB READ ${SHORT} \\d{1,3} ${SHORT} ${HEXL}$`,
  `^MESH START TH PING ${IP6}(?: \\d{1,2})?$`, `^MESH START TH SERVICE ${IP6}$`,
  `^MESH (?:POLL|CANCEL) ${TOKEN}$`, `^MESH PAGE ${TOKEN} \\d{1,3}$`,
  '^MESH ZB (?:DEVICES|NEIGHBORS|REPORTS)(?: \\d{1,2})?$', `^MESH ZB DEVICE ${SHORT}$`,
  '^MESH TH (?:NEIGHBORS|ROUTERS|ADDRS|BR)(?: \\d{1,2})?$'].map(s => new RegExp(s));
const OPS = ['^ZB FORM \\d{1,2}$', '^ZB PERMIT \\d{1,3}$', '^ZB (?:CLOSE|LEAVE)$', `^ZB (?:ON|OFF|TOGGLE) ${SHORT} \\d{1,3}$`,
  `^ZB REPORT ${SHORT} \\d{1,3} ${SHORT} ${SHORT} \\d{1,4} \\d{1,5}$`, '^ZB REMOVE (?:0X)?[0-9A-F]{16}$',
  '^TH FORM \\d{1,2}$', '^TH (?:JOIN|LEAVE)$'].map(s => new RegExp(s));
const canonical = s => s.length <= 115 && /^[ -~]+$/.test(s) && s === s.toUpperCase() && !/ {2}|^ | $/.test(s);
const readOk = c => canonical(c) && READS.some(r => r.test(c)) && (!/ (?:PING|SERVICE) /.test(c) || (c.split(' ')[4] || '').split(':').length > 2);
const opOk = o => canonical(o) && o.length <= 100 && OPS.some(r => r.test(o));
function isAllowed(cmd) {
  if (cmd === 'VERSION' || cmd === 'ZT KEY STATUS' || cmd === 'C5 RESULT' || /^C5 RESULT [23]$/.test(cmd)) return true;
  if (cmd.startsWith('C5 ')) return readOk(cmd.slice(3));
  if (cmd.startsWith('ZT DO ')) return opOk(cmd.slice(6));
  return false;
}
const shortArg = v => { const s = v.trim().toUpperCase().replace(/^0X/, ''); return /^[0-9A-F]{1,4}$/.test(s) ? '0X' + s : null; };
const decArg = (v, max) => { const s = v.trim(); return /^\d+$/.test(s) && +s <= max ? String(+s) : null; };

// ---- USB session (same protocol as app.js) ----
let port = null, reader = null, writer = null, readTask = null, pending = null,
    closing = false, opening = false, verified = false, desync = false, epoch = 0, busy = false;

function log(text) {
  const e = $('log');
  if (e.textContent === 'No live session.') e.textContent = '';
  e.textContent += text;
  while (e.textContent.length > 40000) e.textContent = e.textContent.slice(e.textContent.indexOf('\n') + 1);
  e.scrollTop = e.scrollHeight;
}
const sys = s => log('\n[' + stamp() + ' / ' + s + ']\n');
function link(s) { $('link-status').textContent = s; controls(); }
const ready = () => !!(writer && verified && !pending && !closing && !opening && !desync);

function rejectPending(reason) {
  if (!pending) return;
  const p = pending; pending = null; clearTimeout(p.timer); p.reject(Error(reason)); controls();
}
function feed(s) {
  log(s);
  if (!pending) return;
  pending.buf += s;
  if (pending.buf.length > 32768) { desync = true; rejectPending('Response exceeded 32 KiB; reconnect USB'); return; }
  if (pending.buf.endsWith('NH> ')) {
    const p = pending; pending = null; clearTimeout(p.timer);
    p.resolve(p.buf.slice(0, -4).replace(/\r\n/g, '\n').replace(/\n$/, '')); controls();
  }
}
function request(cmd, handshake = false) {
  if (!writer || pending || closing || desync || (!handshake && !verified)) return Promise.reject(Error('USB not ready'));
  if (!isAllowed(cmd)) return Promise.reject(Error('Command not available on this page: ' + cmd));
  const session = epoch;
  return new Promise((resolve, reject) => {
    const p = {cmd, buf: '', resolve, reject, timer: null};
    pending = p;
    p.timer = setTimeout(() => { if (pending !== p) return; desync = true; rejectPending('Response timeout; reconnect USB'); link('Timeout / reconnect required'); }, 10000);
    log('\n> ' + cmd + '\n');
    writer.write(new TextEncoder().encode('LOCAL ' + cmd + '\n')).catch(e => {
      if (epoch !== session || pending !== p) return;
      desync = true; rejectPending(e.message); link('Write failed / reconnect required');
    });
  });
}
async function connect() {
  if (opening || port) return;
  opening = true; link('Choose the Cardputer USB port.');
  try {
    port = await navigator.serial.requestPort();
    await port.open({baudRate: 115200});
    epoch++;
    writer = port.writable.getWriter(); reader = port.readable.getReader();
    const r = reader, session = epoch, d = new TextDecoder();
    readTask = (async () => {
      try { while (!closing && session === epoch) { const {value, done} = await r.read(); if (done) break; if (value) feed(d.decode(value, {stream: true})); } }
      catch (e) { if (!closing) sys('Read error: ' + e.message); }
      finally {
        try { r.releaseLock(); } catch {}
        if (reader === r) reader = null;
        if (!closing && session === epoch) { desync = true; verified = false; rejectPending('USB ended'); link('USB ended; disconnect and reconnect'); }
      }
    })();
    sys('Port opened / CLI4 handshake');
    await delay(500);
    let version = await request('VERSION', true);
    if (!/^Night Heron ADV R\d[^\n]*\/ CLI4$/m.test(version)) { await delay(250); version = await request('VERSION', true); }
    if (!/^Night Heron ADV R\d[^\n]*\/ CLI4$/m.test(version)) throw Error('Night Heron CLI4 identity not confirmed');
    verified = true;
    $('device-id').textContent = version.split('\n').find(v => /^Night Heron ADV/.test(v)) || version;
    link('CLI4 verified. Reading SENTINEL capabilities…');
    opening = false;
    await refresh(true);
  } catch (e) {
    sys('Connection: ' + e.message);
    if (port) await disconnect(); else link('Connection not established: ' + e.message);
  } finally { opening = false; controls(); }
}
async function disconnect() {
  if (closing) return;
  closing = true; verified = false; epoch++; rejectPending('USB disconnected'); job.cancel = true;
  link('Closing USB session…');
  try { if (reader) await reader.cancel(); } catch {}
  try { if (readTask) await readTask; } catch {}
  try { if (writer) { const w = writer; try { await Promise.race([w.abort(), delay(500)]); } catch {} try { w.releaseLock(); } catch {} } } catch {}
  try { if (port) await port.close(); } catch (e) { sys('Port close: ' + e.message); }
  port = reader = writer = readTask = null; closing = desync = false; busy = false;
  $('device-id').textContent = 'UNVERIFIED DEVICE';
  link('Disconnected / previous observations are stale');
  render();
}

// ---- NH-MESH transactions ----
// C5 RESULT page body: "| " + up to 1400 retained bytes; the firmware inserts "| "
// before any retained line that starts with "NH> " so it cannot end the reply.
function pageText(body) {
  const i = body.indexOf('\n| ');
  return i < 0 ? '' : body.slice(i + 3).replace(/\n\| NH> /g, '\nNH> ');
}
async function c5Exchange(startCmd, matches) {
  let confirming = false;
  for (let attempt = 0; ; attempt++) {
    const r = await request(startCmd);
    if (/request started/.test(r)) break;
    // ZT DO waits for a physical ENTER on the Cardputer before anything is sent.
    if (/ZT DO PENDING/.test(r)) { confirming = true; link('Confirm on the Cardputer: press ENTER on the Zigbee/Thread card (ESC cancels)'); break; }
    if (/^BUSY/m.test(r) && attempt < 8) { await delay(600 + attempt * 200); continue; }
    throw Error(r.split('\n')[0] || 'no reply');
  }
  const deadline = Date.now() + 50000;
  const confirmBy = Date.now() + 33000;
  let ours = !confirming;
  while (Date.now() < deadline) {
    await delay(confirming && !ours ? 700 : 350);
    const body = await request('C5 RESULT');
    const m = body.split('\n')[0].match(/^(.*): (.*) \((\d+) ms\)$/);
    if (!m && confirming && !ours && /NO REQUEST/.test(body)) { if (Date.now() > confirmBy) break; continue; }
    if (!m) throw Error('Unexpected C5 RESULT: ' + body.split('\n')[0]);
    if (!matches(m[1])) {
      if (!ours) { if (Date.now() > confirmBy) throw Error('Not confirmed on the Cardputer (ESC or 30 s); nothing was sent'); continue; }
      throw Object.assign(Error('superseded by ' + m[1]), {superseded: true});
    }
    ours = true;
    if (/BUSY/.test(m[2])) continue;
    if (!/FRAME COMPLETE/.test(m[2])) throw Error('C5 transport: ' + m[2]);
    const head = body.match(/\nPage 1\/3; (\d+) retained bytes( \/ TRUNCATED)?/);
    if (!head) throw Error('C5 frame summary missing');
    let text = pageText(body);
    for (let p = 2; p <= 3 && (p - 1) * 1400 < +head[1]; p++) {
      const more = await request('C5 RESULT ' + p);
      if (!more.startsWith(m[1] + ':')) throw Object.assign(Error('superseded while paging'), {superseded: true});
      text += pageText(more);
    }
    return {text, truncated: !!head[2], ms: +m[3]};
  }
  throw Error('C5 result deadline exceeded');
}
function parse(text, truncated) {
  const records = [];
  for (const line of text.split('\n')) {
    if (!line.startsWith('{')) continue;
    try { const r = JSON.parse(line); if (r && typeof r === 'object' && !Array.isArray(r)) records.push(r); } catch { records.push({t: 'err', code: 'PARTIAL', detail: 'unparsable line'}); }
  }
  const hdr = records[0];
  if (!hdr || hdr.t !== 'hdr') throw Error('No NH-MESH header in reply (is this a v8 C5 mesh image?)');
  if (hdr.v !== 1) throw Error('Incompatible NH-MESH major version ' + hdr.v);
  if (truncated) records.push({t: 'err', code: 'PARTIAL', detail: 'Cardputer retained frame truncated'});
  return {hdr, records: records.slice(1)};
}
// One NH-MESH call. kind 'read' sends "C5 <cmd>"; kind 'op' sends "ZT DO <op>".
async function mesh(cmd, kind = 'read') {
  const start = kind === 'op' ? 'ZT DO ' + cmd : 'C5 ' + cmd;
  const matches = kind === 'op' ? last => /^MESH X \d+ [0-9A-F]{16} /.test(last) && last.endsWith(' ' + cmd) : last => last === cmd;
  for (let attempt = 0; ; attempt++) {
    try {
      const x = await c5Exchange(start, matches);
      const out = parse(x.text, x.truncated);
      observe(cmd, out);
      return out;
    } catch (e) {
      // Another Cardputer request (e.g. the on-screen card) replaced ours; a
      // read is safe to repeat, a signed operation is not.
      if (e.superseded && kind === 'read' && attempt < 2) { sys('Result ' + e.message + '; repeating ' + cmd); continue; }
      if (e.superseded && kind === 'op') throw Error('Result was replaced by another request; check MESH STATUS before repeating');
      noteFailure(e.message);
      throw e;
    }
  }
}

// ---- observation model ----
const obs = {caps: null, capsAt: 0, status: null, wifi: null, zb: null, th: null, lastOk: 0, lastErr: '', lastErrAt: 0, boot: '', list: null, records: []};
const session = {seen: new Set(), observations: []};
function observe(cmd, out) {
  const {hdr, records} = out;
  // A reboot or a different image invalidates everything derived from earlier replies.
  const rebooted = obs.boot && hdr.boot !== obs.boot, reimaged = obs.profile && hdr.profile && hdr.profile !== obs.profile;
  if (rebooted || reimaged) {
    sys('SENTINEL ' + (rebooted ? 'boot changed ' + obs.boot + ' -> ' + hdr.boot : 'profile changed ' + obs.profile + ' -> ' + hdr.profile) + '; earlier state cleared');
    Object.assign(obs, {caps: null, capsAt: 0, status: null, wifi: null, zb: null, th: null, list: null});
    if (job.token) job.cancel = false;
  }
  obs.boot = hdr.boot; obs.profile = hdr.profile || obs.profile; obs.lastOk = Date.now(); obs.lastErr = '';
  for (const r of records) {
    if (r.t === 'caps') { obs.caps = r; obs.capsAt = Date.now(); }
    else if (r.t === 'status') obs.status = r;
    else if (r.t === 'wifi') obs.wifi = r;
    else if (r.t === 'zb.state') obs.zb = r;
    else if (r.t === 'th.state') obs.th = r;
  }
  const key = hdr.boot + '/' + hdr.seq;
  if (!session.seen.has(key)) {
    session.seen.add(key);
    session.observations.push({received: new Date().toISOString(), cmd, boot: hdr.boot, seq: hdr.seq, up_ms: hdr.up, fw: hdr.fw, profile: hdr.profile,
      op: hdr.op, ok: hdr.ok, code: hdr.code, detail: hdr.detail || '', records});
    if (session.observations.length > 500) session.observations.shift();
  }
  const shown = records.filter(r => !['caps', 'status', 'wifi', 'zb.state', 'th.state', 'page'].includes(r.t));
  if (shown.length || !hdr.ok) obs.records = (hdr.ok ? shown : [{t: 'hdr', op: hdr.op, code: hdr.code, detail: hdr.detail || ''}].concat(shown)).map(r => ({r, from: cmd}));
  render();
}
function noteFailure(msg) { obs.lastErr = msg; obs.lastErrAt = Date.now(); render(); }

function meshState() {
  if (!verified) return ['NO USB', 'dim'];
  if (!obs.lastOk) return obs.lastErr ? ['OFFLINE', 'bad'] : ['WAITING', 'dim'];
  if (obs.lastErr && obs.lastErrAt > obs.lastOk) return ['OFFLINE', 'bad'];
  if (Date.now() - obs.lastOk > 30000) return ['STALE', ''];
  const proto = obs.caps ? obs.caps.proto : null;
  if (proto === 'none') return ['UNSUPPORTED', ''];
  const s = obs.status || {};
  if (s.gov === 'FAULT' || s.gov === 'RECOVERY' || (obs.zb && obs.zb.stack === 'fault') || (obs.th && obs.th.stack === 'fault')) return ['FAULT', 'bad'];
  if (s.job && (s.owner === 'ZIGBEE' || s.owner === 'THREAD')) return ['SCANNING', ''];
  if (s.gov === 'RUNNING' || s.gov === 'STOPPING') return ['BUSY', ''];
  if ((proto === 'zb' && obs.zb && obs.zb.net === 'formed') || (proto === 'th' && obs.th && ['child', 'router', 'leader'].includes(obs.th.role))) return ['ATTACHED', 'ok'];
  return ['READY', 'ok'];
}
const fmt = v => v === undefined || v === null || v === '' ? '—' : typeof v === 'boolean' ? (v ? 'YES' : 'NO') : String(v);
function grid(target, pairs) {
  target.replaceChildren(...pairs.map(([k, v]) => { const d = el('div'); d.append(el('small', '', k), el('b', '', fmt(v))); return d; }));
}

// ---- rendering ----
let proto = 'zb';
function render() {
  const [state, cls] = meshState();
  const s = $('mesh-state'); s.textContent = state; s.className = 'state ' + cls;
  $('fresh').textContent = obs.lastOk ? 'Last reply ' + Math.round((Date.now() - obs.lastOk) / 1000) + ' s ago · boot ' + obs.boot + (obs.lastErr ? ' · last error: ' + obs.lastErr : '') : obs.lastErr ? 'Error: ' + obs.lastErr : 'No observation yet.';
  const c = obs.caps || {}, st = obs.status || {}, w = obs.wifi || {};
  grid($('identity'), [['PROFILE', c.profile || obs.profile], ['FIRMWARE', c.fw], ['BOOT', c.boot || obs.boot], ['PROTOCOL', c.proto], ['C5 KEY', c.key === undefined ? undefined : c.key ? 'PROVISIONED' : 'NONE'],
    ['RADIO', st.gov ? st.gov + ' / ' + st.owner : undefined], ['JOB', st.job], ['HEAP', st.heap ? st.heap + ' (min ' + st.heap_min + ')' : undefined], ['WI-FI', w.up === undefined ? undefined : w.up ? w.ip + ' ' + w.rssi + ' dBm' : 'DOWN'], ['FEATURES', c.features]]);
  if (obs.zb && (proto === 'zb' || !obs.th)) {
    const z = obs.zb;
    grid($('network'), [['ZIGBEE STACK', z.stack], ['NETWORK', z.net], ['CHANNEL', z.ch], ['PAN', z.pan], ['EXT PAN', z.xpan], ['PERMIT JOIN', z.permit ? z.permit + ' s' : 'CLOSED'], ['DEVICES', z.devices], ['REPORTS', z.reports], ['NOTE', z.note]]);
  } else if (obs.th) {
    const t = obs.th;
    grid($('network'), [['THREAD STACK', t.stack], ['ROLE', t.role], ['DATASET', t.dataset], ['NAME', t.name], ['CHANNEL', t.ch], ['PAN', t.pan], ['EXT PAN', t.xpan], ['RLOC16', t.rloc], ['PARTITION', t.partition], ['ECHO SERVED', t.echo_served], ['NOTE', t.note]]);
  } else $('network').replaceChildren();
  const tb = $('records').tBodies[0];
  tb.replaceChildren(...obs.records.slice(0, 200).map(({r, from}) => {
    const tr = el('tr');
    const fields = Object.entries(r).filter(([k]) => k !== 't').map(([k, v]) => k + '=' + (typeof v === 'object' ? JSON.stringify(v) : v)).join('  ');
    tr.append(el('td', '', r.t || '?'), el('td', '', from), el('td', '', fields));
    return tr;
  }));
  $('records-line').textContent = obs.records.length ? obs.records.length + ' record(s) · ' + session.observations.length + ' observation(s) this session' : session.observations.length ? session.observations.length + ' observation(s) this session' : 'No records.';
  if (obs.list) { $('page-line').textContent = obs.list.cmd + ' · page ' + obs.list.page + '/' + obs.list.pages + ' · ' + obs.list.total + ' total'; }
  else $('page-line').textContent = '—';
  $('job-line').textContent = job.line;
  controls();
}
function controls() {
  const open = !!port, live = ready() && !busy;
  $('connect').hidden = open; $('connect').disabled = opening || closing || open || !('serial' in navigator);
  $('disconnect').hidden = !open; $('disconnect').disabled = closing || opening;
  $('usb-badge').classList.toggle('live', verified && !desync);
  $('usb-badge').lastChild.textContent = verified && !desync ? ' USB VERIFIED' : open ? ' USB UNVERIFIED' : ' USB DISCONNECTED';
  const runs = p => !!(obs.caps && obs.caps.proto === p);
  // While a job is polling, only CANCEL may issue requests (they share one C5 link).
  const idle = live && !job.token, usable = idle && runs(proto);
  for (const id of ['caps-btn', 'status-btn', 'key-btn']) $(id).disabled = !idle;
  for (const id of ['scan-btn', 'energy-btn', 'interview-btn', 'nbr-btn', 'read-btn', 'device-btn', 'ping-btn', 'svc-btn']) $(id).disabled = !usable;
  $('cancel-btn').disabled = !(ready() && job.token && job.running);
  document.querySelectorAll('[data-list]').forEach(b => { b.disabled = !usable; });
  $('prev-page').disabled = !(usable && obs.list && obs.list.page > 1);
  $('next-page').disabled = !(usable && obs.list && obs.list.page < obs.list.pages);
  const signable = usable && keyInfo.present && obs.caps && obs.caps.key;
  document.querySelectorAll('[data-op]').forEach(b => { b.disabled = !signable; });
  $('export-btn').disabled = !session.observations.length;
  $('zb-jobs').hidden = $('zb-lists').hidden = $('zb-ops').hidden = proto !== 'zb';
  $('th-jobs').hidden = $('th-lists').hidden = $('th-ops').hidden = proto !== 'th';
  $('tab-zb').setAttribute('aria-pressed', String(proto === 'zb')); $('tab-th').setAttribute('aria-pressed', String(proto === 'th'));
}

// ---- actions ----
// Returns the error message, or '' on success.
async function run(label, fn) {
  if (!ready() || busy) return 'busy';
  busy = true; controls(); link(label + '…');
  try { await fn(); link(label + ' complete'); return ''; }
  catch (e) { sys(e.message); link(label + ': ' + e.message); return e.message; }
  finally { busy = false; render(); }
}
const keyInfo = {present: false, fp: ''};
async function checkKey() {
  const r = await request('ZT KEY STATUS');
  const m = r.match(/ZT_KEY=PRESENT FINGERPRINT=([0-9A-Fa-f]{8})/);
  keyInfo.present = !!m; keyInfo.fp = m ? m[1].toUpperCase() : '';
  $('key-line').textContent = m ? 'Cardputer key fingerprint ' + keyInfo.fp + ' (compare with C5 console KEY STATUS)' : /ZT_KEY=ABSENT/.test(r) ? 'Cardputer has no Zigbee/Thread key; operations disabled' : 'Cardputer did not report a key state (R03.8.0 required)';
}
async function refresh(withKey) {
  await run('Reading SENTINEL', async () => {
    const caps = await mesh('MESH CAPS');
    if (!caps.hdr.ok) throw Error('MESH CAPS: ' + caps.hdr.code + ' ' + (caps.hdr.detail || ''));
    if (obs.caps && (obs.caps.proto === 'zb' || obs.caps.proto === 'th')) proto = obs.caps.proto;
    await mesh('MESH STATUS');
    if (withKey) await checkKey();
  });
}

const job = {token: '', running: false, cancel: false, line: 'No job.'};
async function runJob(cmd) {
  const err = await run(cmd.replace(/^MESH START /, ''), async () => {
    let out = await mesh(cmd);
    if (!out.hdr.ok) throw Error(out.hdr.code + ' ' + (out.hdr.detail || ''));
    let j = out.records.find(r => r.t === 'job');
    if (!j) throw Error('no job record');
    job.token = String(j.job).toUpperCase(); job.cancel = false; job.running = true;
    const started = Date.now();
    busy = false; // allow CANCEL while polling
    while (j.state === 'running') {
      job.line = j.op + ' ' + job.token + ' · running ' + Math.round((Date.now() - started) / 1000) + ' s · ' + j.records + ' record(s)';
      render();
      if (Date.now() - started > 180000) throw Error('job still running after 180 s; poll later');
      await delay(1500);
      if (!verified) throw Error('USB ended');
      while (pending) await delay(50);
      if (job.cancel) { job.cancel = false; await mesh('MESH CANCEL ' + job.token); }
      out = await mesh('MESH POLL ' + job.token);
      j = out.records.find(r => r.t === 'job') || j;
      if (!out.hdr.ok) throw Error(out.hdr.code + ' ' + (out.hdr.detail || ''));
    }
    busy = true; job.running = false;
    job.line = j.op + ' ' + job.token + ' · ' + j.state + ' · ' + j.code + (j.detail ? ' · ' + j.detail : '') + ' · ' + j.records + ' record(s)';
    const rows = [];
    for (let p = 1; p <= (j.pages || 0) && p <= 64; p++) {
      const page = await mesh('MESH PAGE ' + job.token + ' ' + p);
      rows.push(...page.records.filter(r => !['job', 'page'].includes(r.t)).map(r => ({r, from: j.op + ' p' + p})));
    }
    if (rows.length) { obs.records = rows; }
  });
  if (err && err !== 'busy') job.line = (job.token ? cmd.replace(/^MESH START /, '') + ' ' + job.token : cmd) + ' · ended: ' + err;
  job.token = ''; job.running = false; render();
}
async function list(cmd, page = 1) {
  await run(cmd, async () => {
    const out = await mesh(cmd + ' ' + page);
    if (!out.hdr.ok) throw Error(out.hdr.code + ' ' + (out.hdr.detail || ''));
    const pg = out.records.find(r => r.t === 'page');
    obs.list = pg ? {cmd, page: pg.page, pages: Math.max(1, pg.pages), total: pg.total} : null;
    if (!out.records.some(r => !['page'].includes(r.t))) obs.records = [];
  });
}
function opFor(kind) {
  const v = id => $(id).value;
  switch (kind) {
    case 'form': { const ch = decArg(v('op-ch'), 26); return ch && +ch >= 11 ? ['ZB FORM ' + ch, 'Form a new Zigbee PAN on channel ' + ch + '?'] : null; }
    case 'permit': { const s = decArg(v('op-permit'), 180); return s && +s >= 1 ? ['ZB PERMIT ' + s, 'Open the network for joining for ' + s + ' s?'] : null; }
    case 'close': return ['ZB CLOSE', 'Close joining now?'];
    case 'on': case 'off': case 'toggle': { const sh = shortArg(v('op-short')), ep = decArg(v('op-ep'), 240); return sh && ep ? ['ZB ' + kind.toUpperCase() + ' ' + sh + ' ' + ep, 'Send On/Off ' + kind.toUpperCase() + ' to ' + sh + ' endpoint ' + ep + '?'] : null; }
    case 'remove': { const ie = v('op-ieee').trim().toUpperCase().replace(/^0X/, ''); return /^[0-9A-F]{16}$/.test(ie) ? ['ZB REMOVE 0X' + ie, 'Ask device 0X' + ie + ' to leave and drop it from the inventory?'] : null; }
    case 'leave': return ['ZB LEAVE', 'Erase the Zigbee network on the C5 and reboot it? Joined devices will need to be re-paired.'];
    case 'thform': { const ch = decArg(v('op-thch'), 26); return ch && +ch >= 11 ? ['TH FORM ' + ch, 'Form a new Thread network on channel ' + ch + '?'] : null; }
    case 'thjoin': return ['TH JOIN', 'Attach using the dataset stored on the C5?'];
    case 'thleave': return ['TH LEAVE', 'Leave the Thread network and erase the stored dataset?'];
  }
  return null;
}
async function operate(kind) {
  const spec = opFor(kind);
  if (!spec) { link('Check the operation fields (short 0X0000-0XFFFF, endpoint 1-240, channel 11-26, permit 1-180 s)'); return; }
  const [op, question] = spec;
  if (!opOk(op)) { link('Operation not allowed: ' + op); return; }
  if (!confirm(question + '\n\nNext, confirm on the Cardputer (Zigbee/Thread card open, press ENTER). It signs and sends:\n' + op)) { link('Cancelled; nothing sent'); return; }
  await run(op, async () => {
    if (!obs.caps || Date.now() - obs.capsAt > 45000) await mesh('MESH CAPS'); // the Cardputer signs only with caps under 60 s old
    const out = await mesh(op, 'op');
    const j = out.records.find(r => r.t === 'job');
    job.line = op + ' · ' + out.hdr.code + (out.hdr.detail ? ' · ' + out.hdr.detail : '') + (j ? ' · job ' + String(j.job).toUpperCase() + ' ' + j.state : '');
    if (!out.hdr.ok) throw Error(out.hdr.code + ' ' + (out.hdr.detail || ''));
    await mesh('MESH STATUS');
  });
}
function exportObservations() {
  const doc = {schema: 'NH-MESH-OBS-1', exported: new Date().toISOString(), source: 'lab/zigbee-thread', cardputer: $('device-id').textContent,
    note: 'Records exactly as returned by the C5; no keys or datasets are present in NH-MESH records.', observations: session.observations};
  const a = el('a'); a.href = URL.createObjectURL(new Blob([JSON.stringify(doc, null, 2)], {type: 'application/json'}));
  a.download = 'nh-mesh-observations-' + new Date().toISOString().replace(/[:.]/g, '-') + '.json'; a.click();
  setTimeout(() => URL.revokeObjectURL(a.href), 1000);
}

window.addEventListener('DOMContentLoaded', () => {
  $('connect').onclick = connect;
  $('disconnect').onclick = disconnect;
  $('caps-btn').onclick = () => refresh(false);
  $('status-btn').onclick = () => run('MESH STATUS', () => mesh('MESH STATUS'));
  $('key-btn').onclick = () => run('Key check', checkKey);
  $('tab-zb').onclick = () => { proto = 'zb'; obs.list = null; render(); };
  $('tab-th').onclick = () => { proto = 'th'; obs.list = null; render(); };
  $('scan-btn').onclick = () => runJob('MESH START ' + proto.toUpperCase() + ' SCAN');
  $('energy-btn').onclick = () => runJob('MESH START ' + proto.toUpperCase() + ' ENERGY');
  $('cancel-btn').onclick = () => { job.cancel = true; link('Cancel requested'); };
  $('interview-btn').onclick = () => { const s = shortArg($('zb-short').value); if (s) runJob('MESH START ZB INTERVIEW ' + s); else link('Short address must be 1-4 hex digits'); };
  $('nbr-btn').onclick = () => { const s = shortArg($('zb-short').value); if (s) runJob('MESH START ZB NBR ' + s); else link('Short address must be 1-4 hex digits'); };
  $('read-btn').onclick = () => {
    const s = shortArg($('zb-short').value), ep = decArg($('zb-ep').value, 240), cl = shortArg($('zb-cluster').value);
    const at = $('zb-attrs').value.split(',').map(shortArg);
    if (!s || !ep || !cl || !at.length || at.length > 8 || at.some(x => !x)) { link('READ needs short, endpoint, cluster and 1-8 attribute ids'); return; }
    runJob('MESH START ZB READ ' + s + ' ' + ep + ' ' + cl + ' ' + at.join(','));
  };
  $('ping-btn').onclick = () => {
    const a = $('th-addr').value.trim().toUpperCase(), n = $('th-count').value.trim() ? decArg($('th-count').value, 10) : '';
    const cmd = 'MESH START TH PING ' + a + (n ? ' ' + n : '');
    if (n === null || !readOk(cmd)) { link('PING needs an IPv6 address and an optional count of 1-10'); return; }
    runJob(cmd);
  };
  $('svc-btn').onclick = () => { const cmd = 'MESH START TH SERVICE ' + $('th-addr').value.trim().toUpperCase(); if (readOk(cmd)) runJob(cmd); else link('ECHO SERVICE needs an IPv6 address'); };
  document.querySelectorAll('[data-list]').forEach(b => { b.onclick = () => list(b.dataset.list, 1); });
  $('prev-page').onclick = () => obs.list && list(obs.list.cmd, obs.list.page - 1);
  $('next-page').onclick = () => obs.list && list(obs.list.cmd, obs.list.page + 1);
  $('device-btn').onclick = () => { const s = shortArg($('dev-short').value); if (s) run('Device ' + s, () => mesh('MESH ZB DEVICE ' + s)); else link('Short address must be 1-4 hex digits'); };
  document.querySelectorAll('[data-op]').forEach(b => { b.onclick = () => operate(b.dataset.op); });
  $('export-btn').onclick = exportObservations;
  setInterval(() => { if (verified) render(); }, 5000);
  render();
});
