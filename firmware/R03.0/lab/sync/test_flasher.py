"""The FLASH page in a real browser against a simulated Cardputer (chip_sim.py). No hardware is touched.

  python3 test_flasher.py            also checks chip_sim.py against Espressif's esptool when that is installed
"""
from pathlib import Path
import base64
import hashlib
import importlib.util
import io
import json
import os
import pty
import re
import select
import subprocess
import sys
import tempfile
import threading
import tty
import urllib.error
import urllib.request
import zipfile

from playwright.sync_api import sync_playwright

from chip_sim import FLASH, Chip, image

HERE = Path(__file__).resolve().parent
TMP = Path(tempfile.mkdtemp())
os.environ['NH_RELEASES'], os.environ['NH_RECOVERY'] = str(TMP / 'releases'), str(TMP / 'recovery')
import serve  # noqa: E402  (reads the two folders above)

APP = 0x10000
sha = lambda d: hashlib.sha256(d).hexdigest()
checks = 0


def ok(value, what):
    global checks
    checks += 1
    assert value, what


# ---- the page's pinned files are the installer's ----
core = (HERE / 'flash-core.js').read_text()
installer = (HERE.parents[1] / 'update-app.sh').read_text()
for name in ('BOOT', 'PART'):
    pin = re.search(rf"^{name} = '([0-9a-f]{{64}})'", installer, re.M)[1]
    ok(f"sha:'{pin}'" in core.split(f'const {name}=')[1].split('\n')[0], f'{name} pin differs from update-app.sh')
web = HERE.parents[3] / 'web-flasher'
for sums in (web / 'SHA256SUMS', web / 'nh-1.0' / 'SHA256SUMS'):
    ok(re.search(r'^([0-9a-f]{64})  NightHeron', sums.read_text(), re.M)[1] in core, f'published build differs from {sums}')

# ---- a board, and two builds in releases/ as build-only.sh leaves them ----
boot, part = os.urandom(19984), os.urandom(3072)
installed, first, second = image('installed'), image('first', 420_000), image('second', 360_000)
APPNAME = serve.BUILD


def board(app=installed, layout=True, **kw):
    f = bytearray(b'\xff' * FLASH)
    f[0:len(boot)] = boot if layout else os.urandom(len(boot))
    f[0x8000:0x8000 + len(part)] = part
    f[0x9000:0xF000] = os.urandom(0x6000)
    f[APP:APP + len(app)] = app
    return Chip(f, **kw)


def release(ident, app, commit):
    d = TMP / 'releases' / ident
    d.mkdir(parents=True)
    (d / APPNAME).write_bytes(app)
    (d / 'SHA256SUMS').write_text(f'{sha(app)}  {APPNAME}\n')
    (d / 'BUILD-INFO.txt').write_text(f'built: x\ncommit: {commit * 8}\nbranch: main\n')


release('20261222-210000', first, 'abcde')
release('20261223-010000', second, '12345')


def package(app, sums=None):
    z = io.BytesIO()
    with zipfile.ZipFile(z, 'w', zipfile.ZIP_DEFLATED) as f:
        f.writestr(f'20261223-020000/{APPNAME}', app)
        f.writestr('20261223-020000/bootloader.bin', boot)
        f.writestr('20261223-020000/SHA256SUMS', f'{sums or sha(app)}  {APPNAME}\n')
        f.writestr('20261223-020000/BUILD-INFO.txt', 'commit: ' + 'fedcb' * 8 + '\n')
    return z.getvalue()


srv = serve.server(0)
threading.Thread(target=srv.serve_forever, daemon=True).start()
URL = f'http://127.0.0.1:{srv.server_port}/'


# ---- the server gives builds to this page only ----
def status(path, data=None, **headers):
    try:
        return urllib.request.urlopen(urllib.request.Request(URL + path, data=data, headers=headers)).status
    except urllib.error.HTTPError as e:
        return e.code


GOOD = f'lab/builds/20261223-010000.bin'
ok(status(GOOD) == 200, 'own page')
ok(status(GOOD, Host='evil.example') == 403, 'another host name')
ok(status(GOOD, **{'Sec-Fetch-Site': 'cross-site'}) == 403, 'another site')
ok(status('lab/builds/..%2f..%2fx.bin') == 404 and status('lab/builds/../../serve.py') in (403, 404), 'outside the folder')
ok(status('lab/saved', first, **{'X-NH-SHA256': sha(first)}) == 403, 'store without an origin')
ok(status('lab/saved', first, Origin='http://evil.example', **{'X-NH-SHA256': sha(first)}) == 403, 'store from another site')
ok(status('lab/saved', first, Origin=URL[:-1], **{'X-NH-SHA256': sha(second)}) == 400, 'store with a wrong checksum')
ok(not (TMP / 'recovery').exists(), 'a refused store leaves nothing behind')

MOCK = r'''(()=>{const b64=b=>{let s='';for(let i=0;i<b.length;i+=8192)s+=String.fromCharCode(...b.subarray(i,i+8192));return btoa(s)};
 class Port extends EventTarget{constructor(){super();this.isOpen=false}getInfo(){return{usbVendorId:0x303a,usbProductId:0x1001}}
  async open(){if(this.isOpen)throw new DOMException('The port is already open.','InvalidStateError');this.isOpen=true;let ctrl;this.readable=new ReadableStream({start(c){ctrl=c}});const me=this;
   this.writable=new WritableStream({async write(d){const r=await window.chipFeed(b64(d));if(r===null){me.isOpen=false;window.usb=new Port();setTimeout(()=>me.dispatchEvent(new Event('disconnect')),30);ctrl.error(new DOMException('The device has been lost.','NetworkError'));throw new DOMException('The device has been lost.','NetworkError')}if(r)ctrl.enqueue(Uint8Array.from(atob(r),c=>c.charCodeAt(0)))}})}
  async setSignals(s){await window.chipSignals(s.dataTerminalReady??null,s.requestToSend??null)}
  async close(){if(this.readable?.locked||this.writable?.locked)throw new TypeError('locked');this.isOpen=false;this.readable=this.writable=null}}
 window.usb=new Port();Object.defineProperty(navigator,'serial',{value:{requestPort:async()=>{window.asked=(window.asked||0)+1;return window.usb}},configurable:true})})();'''

with sync_playwright() as p:
    browser = p.chromium.launch(executable_path=os.environ.get('NH_CHROMIUM', '/usr/bin/chromium'), headless=True, args=['--no-sandbox'])
    context = browser.new_context(viewport={'width': 1440, 'height': 1250}, accept_downloads=True)
    page = context.new_page()
    errors = []
    page.on('pageerror', lambda e: errors.append(str(e)))
    chip = [board()]

    def feed(text):
        try:
            return base64.b64encode(chip[0].feed(base64.b64decode(text))).decode()
        except ConnectionError:
            return None

    page.expose_function('chipFeed', feed)
    page.expose_function('chipSignals', lambda dtr, rts: chip[0].signals(dtr, rts))
    page.add_init_script(MOCK)
    # The test board carries its own bootloader and partition table; swap only those two pins.
    pins = core
    for data, name in ((boot, 'BOOT'), (part, 'PART')):
        old = re.search(rf"const {name}=.*sha:'([0-9a-f]+)'", core)[1]
        pins = pins.replace(old, sha(data))
    page.route('**/flash-core.js', lambda r: r.fulfill(body=pins, content_type='text/javascript'))
    page.route(re.compile('github.io'), lambda r: r.fulfill(body=second, headers={'Access-Control-Allow-Origin': '*'}))

    news = lambda: page.locator('.flash-news b').inner_text()
    idle = lambda: page.wait_for_function("!document.querySelector('#flash-bar')&&document.querySelector('.flash-news')", timeout=90000)
    ready = lambda: not page.locator('#flash-go').is_disabled()

    def start(c, battery=True):
        chip[0] = c
        page.goto('about:blank')
        page.goto(URL + '#flash')
        page.locator('text=Build 20261223-010000').wait_for()
        if battery:
            page.locator('#flash-battery').check()

    def press(name):
        page.get_by_role('button', name=name, exact=True).click()
        idle()

    def pick(text):
        page.locator('.build', has_text=text).click()
        page.wait_for_function("!document.querySelector('#flash-bar')")

    def go():
        ok(page.locator('#flash-write').is_disabled(), 'writing waits for GO')
        page.locator('#flash-go').fill('go')
        page.locator('#flash-write').click()
        idle()

    def untouched(c, before):
        ok(not [r for r in c.touched if r[1]] and c.flash == before, 'nothing may be written')

    shot = lambda name: page.screenshot(path=str(Path(os.environ['NH_PREVIEW_DIR']) / name), full_page=True) if os.environ.get('NH_PREVIEW_DIR') else None

    # 1. The whole way: Lab session, handover of the port, save, write, prove, back to the Lab.
    c = board()
    before = bytes(c.flash)
    start(c, battery=False)
    page.locator('#connect').click()
    page.wait_for_function("document.querySelector('#usb-badge').textContent.includes('VERIFIED')&&!document.querySelector('#usb-badge').textContent.includes('UNVERIFIED')")
    press('CONNECT BOARD')
    ok('POWER' in c.log and '4012 mV' in page.locator('#flash').inner_text(), 'the battery is read first')
    ok(page.evaluate('window.asked') == 1, 'the port is not asked for twice')
    ok('Board connected' in news() and page.evaluate("document.querySelector('#connect').disabled"), f'the Lab stays off the port: {news()}')
    ok('Not identified yet' in page.locator('#flash').inner_text(), 'an unknown build is called unknown')
    pick('Build 20261223-010000')
    ok(not ready() and 'Save what is on the board.' in page.locator('.flash-missing').inner_text(), 'no write before the copy')
    shot('lab-flash-before.png')
    press('SAVE THE INSTALLED APP')
    copies = list((TMP / 'recovery/installed-backups').glob('*/installed-app.bin'))
    ok(len(copies) == 1 and copies[0].read_bytes() == installed, 'the copy is exact')
    ok((copies[0].parent / 'SHA256SUMS').read_text() == f'{sha(installed)}  installed-app.bin\n', 'update-app.sh --restore can use it')
    untouched(c, before)
    ok(ready(), 'everything is in place')
    shot('lab-flash-ready.png')
    go()
    ok('is on the Cardputer, checked by the chip itself' in news(), news())
    end = APP + (len(second) + 4095) // 4096 * 4096
    ok(c.flash[APP:APP + len(second)] == second, 'the build is on the chip')
    ok(c.flash[:APP] == before[:APP] and c.flash[end:] == before[end:], 'settings, bootloader and the rest are as they were')
    ok(all(APP <= a and a + n <= APP + 0x400000 for a, n in c.touched if n), 'only the app area')
    ok(c.mode == 'app' and not page.evaluate('window.usb.isOpen'), 'the board runs again and the port is free')
    shot('lab-flash-done.png')
    page.locator('#connect').click()
    page.wait_for_function("document.querySelector('#usb-badge').textContent.includes('VERIFIED')&&!document.querySelector('#usb-badge').textContent.includes('UNVERIFIED')")
    # 2. And back: the build is recognized, and the copy goes on again.
    press('CONNECT BOARD')
    ok('Build 20261223-010000' in page.locator('#flash .data').inner_text() and 'Safe' in page.locator('#flash').inner_text(), 'an archived build needs no second copy')
    pick('Build 20261223-010000')
    go()
    ok('already holds exactly this build' in news(), 'no needless write')
    pick('Copy ')
    go()
    ok(c.flash[APP:APP + len(installed)] == installed, 'the old app is back')

    # 3. The wrong board, a foreign layout, a locked chip.
    for c, words in ((board(chip_id=23), 'ESP32-C5, SENTINEL'), (board(chip_id=18), 'ESP32-P4'), (board(flags=1), 'locked'), (board(crypt=1), 'locked')):
        before = bytes(c.flash)
        start(c)
        press('CONNECT BOARD')
        ok(words in news() and c.mode == 'app', f'{words}: {news()} / {c.mode}')
        untouched(c, before)
    c = board(layout=False)
    before = bytes(c.flash)
    start(c)
    press('CONNECT BOARD')
    pick('Build 20261223-010000')
    ok('does not have the Night Heron layout' in page.locator('.flash-missing').inner_text(), 'foreign layout')
    if not page.get_by_role('button', name='SAVE THE INSTALLED APP').is_disabled():
        press('SAVE THE INSTALLED APP')
    ok(not ready(), 'a foreign layout is never written')
    press('RESTART AND LET GO')
    ok(c.mode == 'app' and not page.evaluate('window.usb.isOpen'), 'let go')
    untouched(c, before)

    # 4. Battery.
    c = board(second)
    c.battery = 3700
    start(c, battery=False)
    page.locator('#connect').click()
    page.wait_for_function("!document.querySelector('#usb-badge').textContent.includes('UNVERIFIED')")
    page.wait_for_function("document.querySelector('#usb-badge').textContent.includes('VERIFIED')")
    press('CONNECT BOARD')
    pick('Build 20261222-210000')
    ok('Charge the battery above 3900 mV.' in page.locator('.flash-missing').inner_text() and not ready() and not page.locator('#flash-battery').count(), 'a low battery cannot be ticked away')

    # 5. A garbled cable while saving, a bad bit while writing.
    c = board(image('other'))
    c.garble_read = 1
    start(c)
    press('CONNECT BOARD')
    c.garble_read = 2
    press('SAVE THE INSTALLED APP')
    ok(any(f.read_bytes() == image('other') for f in (TMP / 'recovery/installed-backups').glob('*/installed-app.bin')), 'a garbled read is read again')
    pick('Build 20261222-210000')
    c.spoil_write = 1
    go()
    ok('DO NOT rely on this install' in news() and page.locator('.flash-news.failed').count() == 1, news())
    go()
    ok('checked by the chip itself' in news() and c.flash[APP:APP + len(first)] == first, 'the second try repairs it')

    # 6. The cable comes out during a write. G0, connect, repair.
    c = board(second)
    start(c)
    press('CONNECT BOARD')
    pick('Build 20261222-210000')
    c.unplug_after = 5
    go()
    ok('cable came out' in news(), news())
    c.unplug_after = None
    c.held_g0, c.regs[0x60004038] = True, 0
    c.reset('rom')
    press('CONNECT BOARD')
    if not page.get_by_role('button', name='SAVE THE INSTALLED APP').is_disabled():
        press('SAVE THE INSTALLED APP')
        ok('damaged' in news(), news())
    if not page.locator('#flash-battery').is_checked():
        page.locator('#flash-battery').check()
    pick('Build 20261222-210000')
    go()
    ok('checked by the chip itself' in news() and c.flash[APP:APP + len(first)] == first, news())
    ok(c.mode == 'app', 'the watchdog leaves G0 download mode')

    # 7. Files: a CI .zip, and everything that must be refused.
    c = board(second)
    start(c)
    press('CONNECT BOARD')

    def drop(name, data):
        page.locator('#flash-file').set_input_files({'name': name, 'mimeType': 'application/octet-stream', 'buffer': data})
        page.wait_for_function("!document.querySelector('#flash-bar')&&(document.querySelector('.flash-chosen')||document.querySelector('.flash-news.failed'))")
        return page.locator('.flash-chosen').inner_text() if page.locator('.flash-chosen').count() else news()

    ok(drop('cardputer-adv-candidate.zip', package(first)) == 'Build of commit fedcbfe', 'a CI build')
    ok('SHA256SUMS OK' in page.locator('#flash').inner_text(), 'checked against its sums')
    bent = bytearray(first)
    bent[5000] ^= 1
    for name, data, words in (('x.zip', package(first, sha(second)), 'does not match the SHA256SUMS'), ('x.bin', bytes(bent), 'checksum is wrong'),
                              ('x.bin', first[:-40], 'cut short'), ('c5.bin', image('c5', chip=23), 'another chip'), ('notes.bin', b'hello' * 99, 'not an application'),
                              ('x.zip', b'PK\3\4' + bytes(200), 'damaged')):
        got = drop(name, data)
        ok(words in got and not ready(), f'{name}: {got}')
        page.reload()
        page.locator('text=Build 20261223-010000').wait_for()
    # A published build that is not the pinned one.
    pick('NH-1.1')
    ok('does not match its recorded SHA-256' in news(), news())

    # 8. No answer at all.
    c = board()
    c.signals = lambda dtr=None, rts=None: None
    start(c)
    press('CONNECT BOARD')
    ok('hold G0' in news(), news())

    page.set_viewport_size({'width': 390, 'height': 844})
    ok(page.evaluate('document.documentElement.scrollWidth<=innerWidth+2'), 'fits a phone')
    ok(not errors, errors)
    browser.close()

# ---- chip_sim.py itself, judged by the tool every ESP32 is flashed with ----
judged = 'esptool not installed, simulator not cross-checked'
if importlib.util.find_spec('esptool'):
    c = board(held_g0=True)
    master, slave = pty.openpty()
    tty.setraw(slave)
    tty.setraw(master)

    def pump():
        while True:
            if select.select([master], [], [], .1)[0]:
                out = c.feed(os.read(master, 65536))
                while out:
                    out = out[os.write(master, out[:4096]):]

    threading.Thread(target=pump, daemon=True).start()
    (TMP / 'first').write_bytes(first)
    tool = lambda *a: subprocess.run([sys.executable, '-m', 'esptool', '--chip', 'esp32s3', '--port', os.ttyname(slave), '--before', 'no-reset', '--after', 'no-reset', *map(str, a)], capture_output=True, text=True, timeout=120)
    ok('8MB' in tool('flash-id').stdout, 'esptool sees 8 MB')
    ok(tool('read-flash', APP, len(installed), TMP / 'read').returncode == 0 and (TMP / 'read').read_bytes() == installed, 'esptool reads it')
    ok(tool('write-flash', '--flash-mode', 'keep', '--flash-freq', 'keep', '--flash-size', 'keep', APP, TMP / 'first').returncode == 0 and c.flash[APP:APP + len(first)] == first, 'esptool writes it')
    judged = 'simulator agrees with esptool'
srv.shutdown()
print(f'PASS flasher: identify, save, write, verify, restore, refuse, repair; {judged}; {checks} checks')
