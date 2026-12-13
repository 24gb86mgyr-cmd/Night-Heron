// Zigbee/Thread status surface — EXTENDED SERVICES page, same pattern as
// evidence.html: standalone, reuses contract.css + style.css, does not touch
// the generated contract.json/contract.js or the main instrument nav.
//
// This page opens its OWN Web Serial connection (a port can only be held
// open by one page at a time — the same reason evidence.html runs
// standalone rather than sharing app.js's live session). The connect/
// request/feed logic below is the same protocol app.js already uses
// (VERSION handshake, "LOCAL <cmd>\n" framing, NH> terminator, C5's async
// start-then-poll-C5-RESULT pattern for anything prefixed "C5 "), narrowed
// to exactly the two v6.9-experimental commands this page calls.
//
// ZB STATUS / ZB SCAN only exist on a Cardputer build that includes the
// C5Frame.h / BitPirateModes.h additions from this same change, AND a C5
// bridge built with NH_ZIGBEE_EXPERIMENTAL defined (see
// BitPirateC5WirelessExpander docs/EXPERIMENTAL-v6.9-ZIGBEE-THREAD.md). On
// any other build this page will connect fine and report whatever the
// firmware actually says back — "ERR unsupported C5 diagnostic" from the S3
// if C5Frame.h doesn't have this build's allowlist entries yet, or a C5-side
// error if the bridge doesn't have the experimental build. Nothing here
// pretends otherwise.

const $=id=>document.getElementById(id);
const delay=ms=>new Promise(r=>setTimeout(r,ms));
const stamp=()=>new Date().toLocaleTimeString('en-US',{hour12:false});

let port=null,reader=null,writer=null,readTask=null,pending=null,
    closing=false,opening=false,verified=false,desync=false,epoch=0;

function log(text){
  const e=$('log');
  if(e.textContent==='No live session.')e.textContent='';
  e.textContent+=text;
  while(e.textContent.length>40000)e.textContent=e.textContent.slice(e.textContent.indexOf('\n')+1);
  e.scrollTop=e.scrollHeight;
}
function sys(s){log('\n['+stamp()+' / '+s+']\n')}
function link(s){$('link-status').textContent=s;controls()}

function ready(){return !!(writer&&verified&&!pending&&!closing&&!opening&&!desync)}
function controls(){
  const open=!!port;
  $('connect').hidden=open;
  $('connect').disabled=opening||closing||open||!('serial' in navigator);
  $('disconnect').hidden=!open;
  $('disconnect').disabled=closing||opening;
  $('usb-badge').classList.toggle('live',verified&&!desync);
  $('usb-badge').lastChild.textContent=verified&&!desync?' USB VERIFIED':open?' USB UNVERIFIED':' USB DISCONNECTED';
  $('status-btn').disabled=!ready();
  $('scan-btn').disabled=!ready();
}
function rejectPending(reason){
  if(!pending)return;
  const p=pending;pending=null;clearTimeout(p.timer);p.reject(Error(reason));controls();
}
function feed(s){
  log(s);
  if(!pending)return;
  pending.buf+=s;
  if(pending.buf.length>32768){desync=true;rejectPending('Response exceeded 32 KiB; reconnect USB');return}
  if(pending.buf.endsWith('NH> ')){
    const p=pending;pending=null;clearTimeout(p.timer);
    const reply=p.buf.slice(0,-4).replace(/\r\n/g,'\n').replace(/\n$/,'');
    p.resolve(reply);controls();
  }
}
// Only what this page sends. "ZB STATUS"/"ZB SCAN" are stripped of the "C5 "
// prefix by firmware before this check runs there (see main.cpp); the names
// here match C5Frame.h's allowedC5() entries exactly.
function isAllowed(cmd){
  return cmd==='VERSION'||cmd==='C5 ZB STATUS'||cmd==='C5 ZB SCAN'||cmd==='C5 RESULT'||/^C5 RESULT \d$/.test(cmd);
}
async function request(cmd,handshake=false){
  if(!writer||pending||closing||desync||(!handshake&&!verified))throw Error('USB not ready');
  if(!isAllowed(cmd))throw Error('Command not available on this page');
  const session=epoch;
  return new Promise((resolve,reject)=>{
    const p={cmd,buf:'',resolve,reject,timer:null};
    pending=p;
    p.timer=setTimeout(()=>{
      if(pending!==p)return;
      desync=true;rejectPending('Response timeout; reconnect USB');link('Timeout / reconnect required');
    },10000);
    log('\n> '+cmd+'\n');link('Request: '+cmd);
    const w=writer;
    w.write(new TextEncoder().encode('LOCAL '+cmd+'\n')).catch(e=>{
      if(epoch!==session||pending!==p)return;
      desync=true;rejectPending(e.message);link('Write failed / reconnect required');
    });
  });
}
async function connect(){
  if(opening||port)return;
  opening=true;link('Choose the Cardputer USB port.');
  try{
    const selected=await navigator.serial.requestPort();
    port=selected;await port.open({baudRate:115200});
    epoch++;
    writer=port.writable.getWriter();reader=port.readable.getReader();
    const r=reader,session=epoch,d=new TextDecoder();
    readTask=(async()=>{
      try{
        while(!closing&&session===epoch){
          const{value,done}=await r.read();
          if(done)break;
          if(value)feed(d.decode(value,{stream:true}));
        }
      }catch(e){if(!closing)sys('Read error: '+e.message)}
      finally{
        try{r.releaseLock()}catch{}
        if(reader===r)reader=null;
        if(!closing&&session===epoch){
          desync=true;verified=false;rejectPending('USB ended');
          link('USB ended; disconnect and reconnect');
        }
      }
    })();
    sys('Port opened / CLI4 handshake');
    await delay(500);
    let version=await request('VERSION',true);
    if(!/^Night Heron ADV R\d[^\n]*\/ CLI4$/m.test(version)){
      await delay(250);version=await request('VERSION',true);
    }
    if(!/^Night Heron ADV R\d[^\n]*\/ CLI4$/m.test(version))throw Error('Night Heron CLI4 identity not confirmed');
    verified=true;
    $('device-id').textContent=version.split('\n').find(v=>/^Night Heron ADV/.test(v))||version;
    link('CLI4 verified — ready for ZB STATUS / ZB SCAN');
  }catch(e){
    sys('Connection: '+e.message);
    if(port)await disconnect();else link('Connection not established: '+e.message);
  }finally{opening=false;controls()}
}
async function disconnect(){
  if(closing)return;
  closing=true;verified=false;epoch++;rejectPending('USB disconnected');
  link('Closing USB session…');
  try{if(reader)await reader.cancel()}catch{}
  try{if(readTask)await readTask}catch{}
  try{if(writer){const w=writer;try{await Promise.race([w.abort(),delay(500)])}catch{}try{w.releaseLock()}catch{}}}catch{}
  try{if(port)await port.close()}catch(e){sys('Port close: '+e.message)}
  port=reader=writer=readTask=null;closing=desync=false;
  link('Disconnected / previous observations are stale');
  $('device-id').textContent='UNVERIFIED DEVICE';
}

// Same async start-then-poll shape as app.js's remoteResult(), narrowed to
// the two ZB commands. A C5 build without NH_ZIGBEE_EXPERIMENTAL will not
// produce "request started" for these and this surfaces that error as-is,
// rather than pretending the command ran.
async function remoteResult(cmd){
  if(!ready())return;
  const session=epoch;
  $('zb-raw').textContent='Working…';
  try{
    let body=await request(cmd);
    if(!body.includes('request started')){
      $('zb-raw').textContent=body||'(no response)';
      link(body&&/ERR/.test(body)?'Firmware declined — experimental build not present':'Reply complete · '+cmd);
      return;
    }
    const deadline=Date.now()+50000;
    while(Date.now()<deadline&&session===epoch&&verified){
      await delay(1100);
      if(session!==epoch)throw Error('Session ended');
      body=await request('C5 RESULT');
      const first=body.split('\n')[0];
      if(/FRAME COMPLETE/.test(first)){
        const page=body.match(/Page 1\/3; (\d+) retained bytes( \/ TRUNCATED)?\n\| /);
        let text=page?body.slice(page.index+page[0].length):body;
        $('zb-raw').textContent=text||'(empty response)';
        link('Reply complete · '+cmd);
        return;
      }
      if(!/BUSY/.test(first)){$('zb-raw').textContent=body;link('Reply: '+first);return}
    }
    throw Error('Result deadline exceeded; check device or try again');
  }catch(e){
    sys(e.message);link(e.message);$('zb-raw').textContent='Error: '+e.message;
  }finally{controls()}
}

window.addEventListener('DOMContentLoaded',()=>{
  $('connect').onclick=connect;
  $('disconnect').onclick=disconnect;
  $('status-btn').onclick=()=>remoteResult('C5 ZB STATUS');
  $('scan-btn').onclick=()=>{
    if(!confirm('Run a passive 802.15.4/Zigbee channel scan? No pairing or association is attempted.'))return;
    remoteResult('C5 ZB SCAN');
  };
  controls();
});
