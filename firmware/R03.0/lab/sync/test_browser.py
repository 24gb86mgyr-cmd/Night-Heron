from http.server import ThreadingHTTPServer, SimpleHTTPRequestHandler
from pathlib import Path
import threading, functools, tempfile, os
from playwright.sync_api import sync_playwright
root=Path(__file__).resolve().parent
class Quiet(SimpleHTTPRequestHandler):
    def log_message(self,*args): pass
srv=ThreadingHTTPServer(('127.0.0.1',0),functools.partial(Quiet,directory=str(root)))
threading.Thread(target=srv.serve_forever,daemon=True).start()
url='https://example.com/'
mock=r'''(() => {
 let ctrl, scan=''; const enc=new TextEncoder(); window.sent=[];window.nhHold=false;window.nhReset=()=>ctrl.enqueue(enc.encode('Night Heron R03.2.1-COEXIST / CLI4 / HELP\r\nNH> '));
 const payloads={VERSION:'Night Heron ADV R03.0-SYNC / CLI4',POWER:'BATTERY_PCT=82 (estimate)\nUPTIME=0d 01:24:11\nCHARGE=UNKNOWN\nVBUS_MV=N/A\nCPU0_PCT=N/A CPU1_PCT=N/A\nCPU_MHZ=240\nCHIP_TEMP_C=38.1 (estimate)\nADC estimate: 3980 mV; USB/switch affects reading\nRESET=1 HEAP=145000 MIN_HEAP=130000 LARGEST=100000\nMIN=3970 MAX=3990 SPAN=20 mV N=30\nAVG=3980 DELTA=0 SD=2.0 mV GUARD=NORMAL INTERVENTIONS=0',NETINFO:'Wi-Fi: CONNECTED / SAVED\nProfile: SAVED\nC5 direct: ONLINE\nIP: 192.0.2.10 RSSI: -45 dBm', 'GPS STATUS':'SEARCHING UART1 RX15 115200\nBytes=2000 valid NMEA=100 rejected=0\nFIX=NONE quality=0 satellites=0\nTTFF_MS=N/A'};
 const contract='CONTRACT='+window.contractID+'\n'+window.contractModules;payloads['LAB CONTRACT']=contract;payloads['LAB STATUS']='VIEW=INSTRUMENT\nMODULE=power';payloads['SURVEY STATUS']='SURVEY_GEN=4 COUNT=2 RUNNING=0 OBSERVED=1 CLIPPED=0\nSTATE=DUAL BAND COMPLETE\nAGE_MS=1500';payloads['SURVEY PAGE 1']=payloads['SURVEY STATUS']+'\nPAGE=1\nAP|S3|02:00:00:00:00:01|-42|11|WPA2|4C6F63616C\nAP|C5|02:00:00:00:00:02|-58|44|WPA23|52656D6F7465';
 const port={async open(){this.readable=new ReadableStream({start(c){ctrl=c}});this.writable=new WritableStream({write(chunk){const wire=new TextDecoder().decode(chunk);window.sent.push(wire);const cmd=wire.trim().replace(/^LOCAL /,'');let body=payloads[cmd]||'PONG';if(window.nhHold&&cmd==='CONNECT')body='ERR brownout hold; use physical R in NETWORK after checking power';if(window.nhHold&&cmd==='NETINFO')body='Wi-Fi: BROWNOUT HOLD / R RESUME\nBROWNOUT_HOLD=1';if(cmd==='C5 WIFI SCAN5'){scan='WIFI SCAN5';body='C5 request started; poll C5 RESULT'}else if(cmd==='C5 RESULT'){const rows='TestLab | BSSID: 02:00:00:00:00:01 | RSSI: -42 | CH: 44 | 5 GHz | WPA2\nMatching APs: 1\nSCAN COMPLETE\n';body=scan+': FRAME COMPLETE (12 ms)\nPage 1/3; '+rows.length+' retained bytes\n| '+rows}const data=body.replaceAll('\n','\r\n')+'\r\nNH> ';ctrl.enqueue(enc.encode(data.slice(0,9)));setTimeout(()=>ctrl.enqueue(enc.encode(data.slice(9,-2))),10);setTimeout(()=>ctrl.enqueue(enc.encode(data.slice(-2))),20)}})},async close(){}};
 Object.defineProperty(navigator,'serial',{value:{requestPort:async()=>port},configurable:true});
})();'''
with sync_playwright() as p:
    browser=p.chromium.launch(executable_path='/usr/bin/chromium',headless=True,args=['--no-sandbox'])
    page=browser.new_page(viewport={'width':1440,'height':1050},device_scale_factor=1)
    errors=[];page.on('pageerror',lambda e:errors.append(str(e)))
    
    import base64
    page.on('dialog',lambda d:d.accept())
    import json
    contract=json.loads((root/'contract.json').read_text())
    page.evaluate("window.contractID="+json.dumps(contract['id'])+";window.contractModules="+json.dumps("\n".join(f"{i+1:02}|{m[0]}|{m[1]}" for i,m in enumerate(contract['modules']))))
    page.evaluate(mock)
    html=(root/'index.html').read_text().replace('<link rel="stylesheet" href="style.css">','<style>'+ (root/'style.css').read_text()+'</style>')
    html=html.replace('<link rel="stylesheet" href="contract.css">','<style>'+ (root/'contract.css').read_text()+'</style>')
    html=html.replace('<script src="contract.js"></script>','<script>'+ (root/'contract.js').read_text()+'</script>')
    html=html.replace('<script src="dictionary.js"></script>','<script>'+ (root/'dictionary.js').read_text()+'</script>')
    js=(root/'app.js').read_text()
    # Prevent navigation/history policy restrictions in test; all view transitions still run.
    js=js.replace("window.history.replaceState(null,'','#'+id)","void id")
    images={f.stem:'data:image/png;base64,'+base64.b64encode(f.read_bytes()).decode() for f in (root/'assets').glob('*.png')}
    js=js.replace("'assets/'+m.id+'.png'","IMG[m.id]").replace("'assets/heron.png'","IMG.heron")
    html=html.replace('src="assets/heron.png"','src="'+images['heron']+'"')
    import json
    html=html.replace('<script src="app.js"></script>','<script>const IMG='+json.dumps(images)+';'+js+'</script>')
    page.set_content(html);page.locator('.tile').last.wait_for();assert page.locator('.tile').count()==12
    assert page.locator('#overview-metrics').inner_text().find('DISCONNECTED')>=0
    page.screenshot(path=str(Path(os.environ.get('NH_PREVIEW_DIR',tempfile.gettempdir()))/'Night-Heron-Lab-R030-Preview.png'),full_page=True)
    for mid in ['terminal','wexp','nfc','radio','ble','system','power','bus','wifi','console','settings','dictionary','weather','home']:
        page.locator(f'[data-view="{mid}"]').click();assert page.locator('#main').inner_text()
    page.locator('[data-view="bus"]').click();assert page.locator('[data-send="H2 STATUS"]').is_disabled()
    page.locator('[data-view="dictionary"]').click();page.locator('#dict-search').fill('GNSS');assert page.locator('tbody tr').count()>0
    page.locator('#connect').click();page.wait_for_function("document.querySelector('#usb-badge').textContent.includes('VERIFIED')&&!document.querySelector('#usb-badge').textContent.includes('UNVERIFIED')")
    page.locator('[data-view="home"]').click();page.locator('[data-collect="device-view"]').click();page.wait_for_function("document.querySelector('#crumb').textContent.includes('POWER')");page.locator('[data-send="POWER"]').click();page.wait_for_function("document.querySelector('#instrument-data').textContent.includes('82%')");assert '—' in page.locator('#instrument-data').inner_text();page.locator('[data-send="POWER"]').click();page.wait_for_function("window.sent.filter(x=>x==='LOCAL POWER\\n').length===2");page.wait_for_timeout(100)
    page.screenshot(path=str(Path(os.environ.get('NH_PREVIEW_DIR',tempfile.gettempdir()))/'Night-Heron-Lab-R030-Power-Mock.png'),full_page=True)
    page.locator('[data-view="wifi"]').click();page.locator('[data-send="NETINFO"]').click();page.wait_for_function("document.querySelector('#instrument-data').textContent.includes('ONLINE')");page.locator('[data-collect="5"]').click();page.wait_for_function("document.querySelector('#survey-results').textContent.includes('TestLab')");assert 'PARTIAL' not in page.locator('#survey-results').inner_text()
    page.locator('[data-collect="merged"]').click();page.wait_for_function("document.querySelector('#survey-results').textContent.includes('Remote')");assert 'Local' in page.locator('#survey-results').inner_text() and 'S3' in page.locator('#survey-results').inner_text()
    assert page.evaluate('window.sent.includes(\"LOCAL LAB CONTRACT\\n\")')
    page.locator('[data-view="terminal"]').click();before=page.evaluate('window.sent.length');page.locator('#command').fill('LORA TX ABCD');page.locator('#send').click();assert page.evaluate('window.sent.length')==before
    # Export the actual mock-verified CLI4 session and round-trip through the offline workspace.
    page.locator('[data-view="console"]').click()
    with page.expect_download() as download:
        page.get_by_role('button',name='EXPORT SESSION JSON').click()
    exported=json.loads(Path(download.value.path()).read_text())
    assert exported['schema']==1 and exported['handshake']['contract'].startswith('CONTRACT='+contract['id'])
    evidence=browser.new_page(accept_downloads=True)
    evidence_errors=[];evidence.on('pageerror',lambda e:evidence_errors.append(str(e)))
    evidence.goto('http://127.0.0.1:'+str(srv.server_port)+'/evidence.html')
    evidence.locator('#file-a').set_input_files({'name':'session.json','mimeType':'application/json','buffer':json.dumps(exported).encode()})
    evidence.wait_for_function("document.querySelector('#meta-a').textContent.includes('MATCH')")
    modified=json.loads(json.dumps(exported))
    modified['history'].append({'cmd':'STATUS','body':'<img src=x onerror=alert(1)>','time':123})
    if len(modified['history'])>180: modified['history']=modified['history'][-180:]
    evidence.locator('#file-b').set_input_files({'name':'comparison.json','mimeType':'application/json','buffer':json.dumps(modified).encode()})
    evidence.wait_for_function("document.querySelector('#meta-b').textContent.includes('MATCH')")
    evidence.locator('#search').fill('STATUS')
    evidence.get_by_role('button',name='STATUS',exact=True).click()
    assert '<img src=x onerror=alert(1)>' in evidence.locator('#body-b').inner_text()
    assert evidence.locator('#body-b img').count()==0
    assert 'same supported firmware' in evidence.locator('#compatibility').inner_text()
    evidence.locator('#clear-evidence').click()
    assert evidence.locator('#rows tr').count()==0 and not evidence_errors
    evidence.close()
    page.locator('#disconnect').click();page.wait_for_function("document.querySelector('#usb-badge').textContent.includes('DISCONNECTED')")
    page.locator('[data-view="power"]').click();assert 'STALE' in page.locator('#freshness').inner_text()
    page.set_viewport_size({'width':390,'height':844});page.locator('[data-view="home"]').click();assert page.evaluate('document.documentElement.scrollWidth <= innerWidth+2')
    page.evaluate("window.contractID='legacy'");page.evaluate(mock);page.locator('#connect').click();page.wait_for_function("document.querySelector('#link-status').textContent.includes('contract mismatch')");page.locator('[data-view="wifi"]').click();assert page.locator('[data-collect="merged"]').is_disabled() and page.locator('[data-send="SURVEY START"]').is_disabled();page.locator('#disconnect').click();page.wait_for_function("document.querySelector('#usb-badge').textContent.includes('DISCONNECTED')")
    page.evaluate("window.contractID="+json.dumps(contract['id']));page.evaluate(mock);page.locator('#connect').click();page.wait_for_function("document.querySelector('#link-status').textContent.includes('Shared contract verified')");page.locator('[data-view="wifi"]').click();page.evaluate('window.nhHold=true');page.locator('[data-send="CONNECT"]').click();page.wait_for_function("document.querySelector('#link-status').textContent.includes('Brownout hold')");assert page.locator('[data-send="CONNECT"]').is_disabled();page.evaluate('window.nhHold=false');page.locator('[data-send="NETINFO"]').click();page.wait_for_function("!document.querySelector('[data-send=CONNECT]').disabled");before=page.evaluate('window.sent.length');page.evaluate('window.nhReset()');page.wait_for_function("document.querySelector('#usb-badge').textContent.includes('DISCONNECTED')");assert page.evaluate('window.sent.length')==before;assert 'reboot observed' in page.locator('#link-status').inner_text();page.locator('#connect').click();page.wait_for_function("document.querySelector('#link-status').textContent.includes('Shared contract verified')");page.locator('#disconnect').click();page.wait_for_function("document.querySelector('#usb-badge').textContent.includes('DISCONNECTED')")
    direct=browser.new_page()
    direct.route('**/api/c5/health',lambda route: route.fulfill(json={'state':'ONLINE','detail':'Matching framed PONG','endpoint':'192.0.2.1:2323','age_ms':0,'rtt_ms':42}))
    direct.goto('http://127.0.0.1:'+str(srv.server_port)+'/')
    direct.wait_for_function("document.querySelector('#c5-host-badge').textContent.includes('ONLINE')")
    assert 'USB DISCONNECTED' in direct.locator('#usb-badge').inner_text()
    assert '42 ms' in direct.locator('#c5-host-note').inner_text()
    assert 'S3 → C5 ROUTE' in direct.locator('#overview-metrics').inner_text()
    direct.close()
    assert not errors, errors
    browser.close()
srv.shutdown();print('PASS: 12-module deck, all routes, dictionary filter, fragmented USB mock handshake, POWER parsing, repeated snapshots, C5 result polling, merged survey, contract, prohibited command rejection, stale data after disconnect, mobile layout; no JavaScript errors.')
