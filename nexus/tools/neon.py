"""NEON • read-only viewer for the standalone Night Heron Pi monitor."""
import argparse
import http.server
import json
import re
import secrets
import subprocess
import threading
import time
import webbrowser

REMOTE = """while read -r request; do
  [ "$request" = snapshot ] || exit 1
  python3 -IB /usr/local/lib/nh-sentinel-watch/sentinel_watch.py json || echo null
done"""
STATES = {"ONLINE", "DEGRADED", "UNREACHABLE", "STALE"}


def decode(line):
    data = json.loads(line)
    if not isinstance(data, dict) or data.get("state") not in STATES:
        raise ValueError
    if not all(type(data.get(k)) is int and data[k] >= 0
               for k in ("probes", "passed", "window", "window_passed")):
        raise ValueError
    if not (data["passed"] <= data["probes"] and data["window_passed"] <= data["window"] <= 120):
        raise ValueError
    if len(data.get("history", [])) > 120 or len(data.get("events", [])) > 12:
        raise ValueError
    if data["state"] != "ONLINE":
        data["radio"] = None
        data["rtt_ms"] = None
    return data


class Feed:
    def __init__(self):
        self.last = (0, {"notice": "Waiting for SSH login"})

    def read(self):
        stamp, data = self.last
        if stamp and time.monotonic() - stamp >= 10:
            return {"notice": "SSH feed delayed. C5 state unknown."}
        return data

    def follow(self, proc):
        try:
            while True:
                start = time.monotonic()
                proc.stdin.write(b"snapshot\n")
                proc.stdin.flush()
                line = proc.stdout.readline(131073)
                if not line or len(line) > 131072:
                    break
                try:
                    data = decode(line)
                except (ValueError, TypeError, RecursionError):
                    data = {"notice": "Snapshot unavailable. Check the Pi monitor."}
                self.last = (start, data)
                time.sleep(4)
        except (OSError, ValueError):
            pass
        finally:
            self.last = (0, {"notice": "SSH disconnected. Restart NEON to reconnect."})


class Handler(http.server.BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def do_GET(self):
        if self.headers.get("Host") != "127.0.0.1:%s" % self.server.server_port:
            return self.send_error(403)
        if self.path == self.server.route:
            body, kind = PAGE.encode(), "text/html"
        elif self.path == self.server.route + "snapshot":
            body, kind = json.dumps(self.server.feed.read()).encode(), "application/json"
        else:
            return self.send_error(404)
        self.send_response(200)
        self.send_header("Content-Type", kind + "; charset=utf-8")
        self.send_header("Cache-Control", "no-store")
        self.send_header("Referrer-Policy", "no-referrer")
        self.send_header("X-Content-Type-Options", "nosniff")
        self.send_header("Content-Security-Policy", "default-src 'none'; connect-src 'self'; "
                         "style-src 'unsafe-inline'; script-src 'unsafe-inline'; frame-ancestors 'none'; base-uri 'none'")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)


def server(feed):
    httpd = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Handler)
    httpd.route = "/" + secrets.token_urlsafe(24) + "/"
    httpd.feed = feed
    return httpd


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("pi", help="SSH destination, user@host")
    parser.add_argument("--no-open", action="store_true")
    args = parser.parse_args()
    if not re.fullmatch(r"[a-z_][a-z0-9_-]*@[A-Za-z0-9][A-Za-z0-9.-]*", args.pi):
        parser.error("Expected user@host")
    feed = Feed()
    with server(feed) as httpd:
        url = "http://127.0.0.1:%d%s" % (httpd.server_port, httpd.route)
        print("NEON  •  Ctrl+C closes the viewer. Pi monitoring continues.\n" + url, flush=True)
        cmd = ["ssh", "-T", "-o", "StrictHostKeyChecking=yes", "-o", "ConnectTimeout=8",
               "-o", "ServerAliveInterval=8", "-o", "ServerAliveCountMax=2", args.pi, REMOTE]
        proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE)
        try:
            threading.Thread(target=feed.follow, args=(proc,), daemon=True).start()
            while not feed.last[0] and proc.poll() is None:
                time.sleep(.1)
            if proc.poll() is not None:
                raise SystemExit("SSH session ended before the first snapshot. Check your Pi login.")
            if not args.no_open:
                webbrowser.open(url)
            httpd.serve_forever()
        except KeyboardInterrupt:
            pass
        finally:
            proc.terminate()
            try:
                proc.wait(timeout=3)
            except subprocess.TimeoutExpired:
                proc.kill()
                proc.wait()


PAGE = r"""<!doctype html>
<html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<title>NEON · Night Heron</title>
<style>
*{box-sizing:border-box}body{background:#0a1119;color:#eef4f9;font:15px system-ui;margin:0}
main{max-width:1120px;margin:auto;padding:30px 4%}header,article,.row,footer{display:flex;align-items:center;justify-content:space-between;gap:14px;flex-wrap:wrap}
header{padding-bottom:22px;border-bottom:1px solid #293744}b{font-size:21px;letter-spacing:3px}
small,button,footer,aside{font:12px ui-monospace,monospace;letter-spacing:1px;color:#a4b8cc}
h1{font-size:clamp(28px,5vw,44px);margin:7px 0;letter-spacing:-1.6px}article{padding:30px 0}
#badge{padding:10px 17px;border:1px solid currentColor;border-radius:24px;color:#ffc579;font:bold 14px monospace}
#badge[data-state=ONLINE]{color:#58e7ba;background:#102d2a}#badge[data-state=UNREACHABLE]{color:#ff8a82}
.grid{display:grid;grid-template-columns:repeat(4,1fr);gap:12px}section{padding:20px;background:#111e2a;border:1px solid #263949;border-radius:14px;min-width:0}
strong{display:block;font:600 clamp(21px,3vw,31px) system-ui;margin:9px 0 5px;letter-spacing:-1px}
p{margin:0;color:#afc3d4;font-size:14px;line-height:1.6}h2{margin:0;font-size:17px;font-weight:550}
button{border:0;border-radius:6px;background:#1b3041;padding:9px 12px;cursor:pointer}
button[aria-pressed=true]{background:#a4deff;color:#0a1825}.chart{margin:14px 0}
canvas{display:block;width:100%;height:194px;margin:10px 0} .lower{grid-template-columns:1fr 1fr}
.row{border-top:1px solid #273846;margin-top:12px;padding-top:12px;font:14px monospace}
footer{margin-top:22px;letter-spacing:0}em{color:#5debc3;font-style:normal}#notice{color:#ffcf84;margin:0 0 16px}
@media(max-width:700px){.grid{grid-template-columns:repeat(2,1fr)}.lower{grid-template-columns:1fr}section{padding:14px}header small{font-size:10px}}
</style>
<main>
<header><b><em>◢</em> NEON</b><small>NIGHT HERON &nbsp; / &nbsp; WATCHTOWER</small></header>
<article><div><small>ORANGE PI ZERO 3W &nbsp; → &nbsp; ESP32-C5</small><h1>NEXUS · SENTINEL</h1><p id="stamp"></p></div>
<div id="badge" role="status">CONNECTING</div></article>
<p id="notice"></p>
<div id="details" hidden>
<div class="grid" id="metrics"></div>
<section class="chart"><div class="row" style="border:0;padding:0;margin:0"><h2 id="heading"></h2><div>
<button id="rtt">Latency</button> <button id="signal">Signal</button></div></div>
<canvas aria-label="Completed probes from oldest to newest"></canvas><p id="legend"></p></section>
<div class="grid lower"><section><h2>Radio link</h2><div id="radio"></div></section>
<section><h2>State changes · UTC</h2><div id="events"></div></section></div>
</div>
<footer><span>READ ONLY &nbsp; / &nbsp; SSH</span><span>Pi snapshots every 4 s · PING normally every 30 s</span></footer>
</main>
<script>
const $=id=>document.getElementById(id), put=(id,t)=>$(id).textContent=t
let data=null,signal=false
function item(parent,tag,t){const e=document.createElement(tag);e.textContent=t;parent.append(e);return e}
function row(id,k,v){const e=item($(id),'div','');e.className='row';item(e,'p',k);item(e,'span',v)}
function metric(k,v,n){const e=item($('metrics'),'section','');item(e,'small',k);item(e,'strong',v);item(e,'p',n)}
const ms=v=>Number.isFinite(v)?v+' ms':'—', utc=t=>t?t.slice(11,19):'—'
function chart(){
 if(!data)return
 const samples=data.history||[], vals=samples.map(s=>signal?s.radio?.rssi_dbm:s.ms), good=vals.filter(Number.isFinite)
 $('signal').setAttribute('aria-pressed',signal);$('rtt').setAttribute('aria-pressed',!signal)
 put('heading',signal?'Signal strength · dBm':'Round trip · ms')
 const c=document.querySelector('canvas');c.hidden=!good.length;c.style.display=good.length?'block':'none'
 $('legend').style.marginTop=good.length?'0':'15px'
 if(!good.length){put('legend',data.history?'Waiting for completed samples with this measurement.':'History requires the radio monitor upgrade (#36).');return}
 const w=c.clientWidth,h=c.clientHeight,d=devicePixelRatio||1;c.width=w*d;c.height=h*d
 const ctx=c.getContext('2d');ctx.scale(d,d)
 const min=signal?Math.min(-90,...good):0,max=signal?Math.max(-30,...good):Math.ceil(Math.max(20,...good)/20)*20
 ctx.font='11px monospace'
 for(let i=0;i<5;i++){let y=12+i*(h-26)/4;ctx.fillStyle='#293e50';ctx.fillRect(45,y,w-45,1);ctx.fillStyle='#a2bdcf';ctx.fillText(Math.round(max-(max-min)*i/4),1,y+4)}
 let prev=null
 vals.forEach((v,i)=>{
 const x=46+(w-52)*(i+.5)/vals.length
 if(!Number.isFinite(v)){ctx.fillStyle='#ffae79';ctx.fillRect(x-1,h-20,3,9);prev=null;return}
 const y=12+(max-v)/(max-min)*(h-26)
 ctx.fillStyle=ctx.strokeStyle=signal?'#5debc3':'#87ccff';ctx.lineWidth=2
 if(prev){ctx.beginPath();ctx.moveTo(...prev);ctx.lineTo(x,y);ctx.stroke()}
 ctx.beginPath();ctx.arc(x,y,vals.length>60?1.6:3,0,7);ctx.fill();prev=[x,y]
 })
 put('legend',utc(samples[0].at)+' – '+utc(samples.at(-1).at)+' UTC · '+good.length+'/'+vals.length+' completed cycles with data · Orange marks missing readings')
}
function clearView(t){data=null;$('details').hidden=true;put('badge','UNKNOWN');$('badge').dataset.state='';put('stamp','No current snapshot');put('notice',t)}
function render(d){
 if(d.notice)return clearView(d.notice)
 data=d;$('details').hidden=false;put('badge',d.state);$('badge').dataset.state=d.state
 put('stamp','Last PING · '+d.checked.slice(0,19).replace('T',' ')+' UTC')
 put('notice',d.state==='STALE'?'Monitor overdue. Values below are historical.':d.error?'Last PING failed · '+d.error:d.radio_error?'STATUS failed · '+d.radio_error:'')
 for(const id of ['metrics','radio','events'])$(id).replaceChildren()
 metric('PONG',d.passed+' / '+d.probes,'Since monitor start')
 metric('LATEST RTT',ms(d.rtt_ms),d.consecutive_misses+' consecutive misses')
 metric('MEDIAN',ms(d.median_ms),d.window_passed+' / '+d.window+' recent replies')
 metric('P95',ms(d.p95_ms),d.recoveries+' outage recoveries')
 const r=d.radio
 row('radio','Signal',r?r.rssi_dbm+' dBm':'—')
 row('radio','Band / channel',r?r.band+' / '+r.channel:'—')
 row('radio','Pi as reported by C5',r?.nexus_reported||'Unknown')
 row('radio','Last STATUS attempt',d.radio_checked?utc(d.radio_checked)+' UTC':'—')
 item($('radio'),'p',r?'C5 self-report over TCP. Reverse connectivity needs independent verification.':'No fresh radio report.')
 for(const [t,state] of d.events.slice(-5).reverse())row('events',t.slice(0,19).replace('T',' '),state)
 chart()
}
$('signal').onclick=()=>{signal=true;chart()};$('rtt').onclick=()=>{signal=false;chart()};window.onresize=chart
async function update(){
 const ctl=new AbortController(), timer=setTimeout(()=>ctl.abort(),5000)
 try{const res=await fetch('snapshot',{signal:ctl.signal,cache:'no-store'});if(!res.ok)throw Error();render(await res.json())}
 catch{clearView('Viewer unavailable. Check the local terminal.')}
 finally{clearTimeout(timer);setTimeout(update,4000)}
}
update()
</script></html>"""

if __name__ == "__main__":
    main()
