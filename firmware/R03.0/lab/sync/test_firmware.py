"""The Lab against today's firmware: the real main.cpp (on the simulated Cardputer of tests/screens) answers the real
page over a simulated USB port. Catches the two drifting apart, which a test with invented answers cannot."""
from pathlib import Path
import os
import select
import shutil
import subprocess
import tempfile
import threading

from playwright.sync_api import sync_playwright

import serve

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
tmp = Path(tempfile.mkdtemp())
shutil.copytree(ROOT / 'src', tmp / 'src')
shutil.copy(ROOT / 'tests/screens/MeshCoreInstrument.h', tmp / 'src')
subprocess.run([os.environ.get('CXX', 'c++'), '-std=gnu++17', '-O1', '-w', '-I', ROOT / 'tests/screens/board', '-I', tmp / 'src',
                f'-DFIRMWARE="{tmp}/src/main.cpp"', ROOT / 'tests/lab/console.cpp', '-o', tmp / 'console'], check=True)
board = subprocess.Popen([tmp / 'console'], stdin=subprocess.PIPE, stdout=subprocess.PIPE, bufsize=0)


def feed(text=''):
    board.stdin.write(text.encode())
    out = b''
    while not out.endswith(b'NH> '):
        assert select.select([board.stdout], [], [], 10)[0], f'no answer to {text!r}: {out!r}'
        out += os.read(board.stdout.fileno(), 65536)
    return out.decode()


feed()  # the start-up banner
UNKNOWN = feed('LOCAL NOSUCHWORD\n').split('\r\n')[0].split('NOSUCHWORD')[0].strip()
assert len(UNKNOWN) > 4, UNKNOWN
srv = serve.server(0)
threading.Thread(target=srv.serve_forever, daemon=True).start()
MOCK = '''(()=>{let ctrl;const port={getInfo:()=>({}),async open(){this.readable=new ReadableStream({start(c){ctrl=c}});this.writable=new WritableStream({async write(d){ctrl.enqueue(new TextEncoder().encode(await window.board(new TextDecoder().decode(d))))}})},async close(){}};
 Object.defineProperty(navigator,'serial',{value:{requestPort:async()=>port},configurable:true})})();'''
with sync_playwright() as p:
    browser = p.chromium.launch(executable_path=os.environ.get('NH_CHROMIUM', '/usr/bin/chromium'), headless=True, args=['--no-sandbox'])
    page = browser.new_page(viewport={'width': 1440, 'height': 1050})
    errors = []
    page.on('pageerror', lambda e: errors.append(str(e)))
    page.on('dialog', lambda d: d.accept())
    page.expose_function('board', feed)
    page.add_init_script(MOCK)
    page.goto(f'http://127.0.0.1:{srv.server_port}/')
    page.locator('#connect').click()
    page.wait_for_function("document.querySelector('#link-status').textContent.includes('Shared contract verified')")
    asked, wrong = 0, []
    modules = page.evaluate('NH_CONTRACT.modules.map(m=>[m[0],m[4]])')
    for module, commands in modules:
        page.locator(f'[data-view="{module}"]').click()
        for cmd in commands:
            before = page.evaluate('history.length')
            count = page.evaluate('received')
            page.locator(f'[data-send="{cmd}"]').first.click()
            page.wait_for_function(f'received==={count + 1}&&!pending')
            answer = page.evaluate('snapshots.get(%r)?.body||""' % cmd)
            asked += 1
            # No network, card or reader here, so refusals are expected; not knowing the word is not.
            if not answer.strip() or UNKNOWN in answer:
                wrong.append(f'{module}: {cmd} -> {answer[:90]!r}')
    for module, commands in modules:
        shown, total = page.evaluate(f"(p=>[p.filter(x=>x[1]!=='—').length,p.length])(pairs({module!r}))")
        print(f'  {module:9} {len(commands):2} commands, {shown}/{total} readings')
        if not shown:
            wrong.append(f'{module}: no reading understood')
    if os.environ.get('NH_PREVIEW_DIR'):
        page.locator('[data-view="system"]').click()
        page.screenshot(path=str(Path(os.environ['NH_PREVIEW_DIR']) / 'lab-real-firmware.png'), full_page=True)
    assert not wrong, '\n'.join(wrong)
    assert not errors, errors
    browser.close()
board.kill()
srv.shutdown()
print(f'PASS Lab against the real firmware: contract verified, {asked} commands answered')
