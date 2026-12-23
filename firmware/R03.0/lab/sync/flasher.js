'use strict';
/* FLASH: put an application on the Cardputer over this Mac's USB port, from the browser (Web Serial).
   Only the app area at 0x10000 is ever written. Order: identify the board, save what is on it, choose a build,
   write, let the chip prove it. Uses app.js (el, panel, $, port, disconnect, ask, saveFile) and flash-core.js. */
const NHFlasher=(function(){
 const F=FlashCore,LIB='./vendor/esptool-js-0.7.1.js',SAFE=10*60*1000;
 let loader=null,transport=null,board=null,installed=null,choice=null,battery=null,trust=false,busy='',done=0,total=0,news='',bad='',safe=false,builds=[],saved=[],listed=false,keep=null,unfinished=false,leaving=false;
 const kb=n=>(n/1048576).toFixed(2)+' MB',short=s=>s.slice(0,8);
 const say=(s,wrong)=>{news=wrong?'':s;bad=wrong?s:'';if(s)sys('FLASH / '+s);draw()};
 const step=(what,n=0)=>{busy=what;done=0;total=n;draw()};
 const progress=n=>{done=n;const b=$('flash-bar');if(b){b.value=done;b.max=total||1}const t=$('flash-pct');if(t)t.textContent=total?Math.floor(100*done/total)+'%':''};
 const quiet={clean(){},writeLine(){},write(){}};
 const read=async url=>{const r=await fetch(url,{cache:'no-store'});if(!r.ok)throw Error('Answer '+r.status);return new Uint8Array(await r.arrayBuffer())};
 async function lists(){for(const [word,set] of [['builds',v=>builds=v],['saved',v=>saved=v]])try{const r=await fetch('/lab/'+word+'.json',{cache:'no-store'});if(!r.ok)throw 0;set(await r.json());listed=true}catch{listed=false}draw()}
 const known=sha=>{const p=F.PUBLISHED.find(x=>x.sha===sha),b=builds.find(x=>x.sha===sha),s=saved.find(x=>x.sha===sha);return p?p.name:b?'Build '+b.id+(b.commit?' / commit '+b.commit:''):s&&s.name?s.name:'A build this Mac has no record of'};
 const voltage=()=>battery&&Date.now()-battery.time<SAFE?battery.mv:null;
 const charged=()=>voltage()===null?trust:voltage()>F.MIN_MV;
 /* Every reason the write button stays off, in the order to fix them. */
 function missing(){const m=[];if(!board)m.push('Connect the board.');else if(!board.layout)m.push('This board does not have the Night Heron layout.');
  if(board&&!safe)m.push('Save what is on the board.');if(!choice)m.push('Choose a build.');
  if(!charged())m.push(voltage()===null?'Confirm the battery.':'Charge the battery above '+F.MIN_MV+' mV.');return m}
 async function region(at,size,note){ // read in pieces; the chip's own MD5 of each piece must agree
  const out=new Uint8Array(size),PIECE=0x40000;for(let o=0;o<size;o+=PIECE){const n=Math.min(PIECE,size-o);let ok=false;
   for(let t=0;t<3&&!ok;t++)try{const d=await loader.readFlash(at+o,n,note?(_,g)=>progress(o+g):null);if(d.length===n&&F.md5(d)===await loader.flashMd5sum(at+o,n)){out.set(d,o);ok=true}}catch(e){if(!transport)throw e;await transport.drainInput()}
   if(!ok)throw Error('The USB link keeps garbling data. Try another cable or port.')}
  return out}
 const pinned=async p=>await F.sha256(await region(p.at,p.size))===p.sha;
 const layout=async()=>await pinned(F.BOOT)&&await pinned(F.PART);
 async function connectBoard(){
  if(busy)return;news=bad='';step('Looking for the board');let selected=port;
  try{
   if(port&&verified&&!desync){const body=await ask('POWER');const mv=body?parsePower(body).adc:null;if(mv)battery={mv,time:Date.now()}}
   if(!selected)selected=await navigator.serial.requestPort({filters:[{usbVendorId:0x303a}]});
   if(port)await disconnect();
   const lib=await import(LIB);transport=new lib.Transport(selected,false);transport.trace=()=>{};transport.setDeviceLostCallback(()=>lost(selected));selected.addEventListener?.('disconnect',()=>lost(selected),{once:true});
   loader=new lib.ESPLoader({transport,baudrate:115200,romBaudrate:115200,serialOptions:{bufferSize:16384},terminal:quiet});controls();
   try{await loader.detectChip('default_reset')}catch{throw Error('No answer. Unplug the Cardputer, hold G0, plug it back in, let go of G0, then connect again.')}
   const chip=loader.chip.CHIP_NAME;
   if(chip!=='ESP32-S3'){await restart();throw Error('That port is an '+chip+(chip==='ESP32-C5'?', SENTINEL':'')+', not the Cardputer. It was restarted and nothing was written.')}
   const sec=await loader.getSecurityInfo(),locked=sec.parsedFlags.SECURE_BOOT_EN||sec.parsedFlags.SECURE_DOWNLOAD_ENABLE||[1,2,4,7].includes(sec.flashCryptCnt);
   if(locked){await restart();throw Error('The board is locked (secure boot or flash encryption). Nothing was written.')}
   await loader.runStub();const size=await loader.detectFlashSize();if(size!=='8MB'){await restart();throw Error('Expected 8 MB of flash, found '+(size||'none')+'. Nothing was written.')}
   step('Reading what is on it');board={chip,size,layout:await layout()};safe=false;installed=null;await inspect();
   say(board.layout?'Board connected.':'Connected, but its bootloader or partition table is not Night Heron\'s. This page will not write to it.',!board.layout)
  }catch(e){const text=e.name==='NotFoundError'?'No port chosen.':e.message,told=!transport&&bad;await drop();if(!told)say(text,true)}
  finally{busy='';draw()}}
 /* What is installed: its length from the segment headers, its SHA-256 from the hash inside the image. */
 async function inspect(){
  try{const head=await region(F.APP,0x1000);let n=null,at=24;const u=(d,o)=>(d[o]|d[o+1]<<8|d[o+2]<<16|d[o+3]<<24)>>>0;
   if(head[0]!==0xE9||head[1]<1||head[1]>16)throw Error('none');
   for(let i=0;i<head[1];i++){const h=await region(F.APP+at,8);at+=8+u(h,4);if(at>F.LIMIT)throw Error('none')}
   n=at+(15-at%16)+1+(head[23]===1?32:0);
   const sum=await loader.flashMd5sum(F.APP,n);installed={length:n,md5:sum,sha:'',name:''};
   // A copy already on this Mac with the same length and the same MD5 is the same application.
   for(const [word,list] of [['saved',saved],['builds',builds]])for(const x of list)if(!safe&&x.size===n)try{const d=await F.checkImage(await read('/lab/'+word+'/'+x.id+'.bin'));if(F.md5(d)===sum){installed.sha=x.sha;installed.name=known(x.sha);installed.copy=x.id;safe=true}}catch{}
  }catch(e){if(e.message!=='none')throw e;installed={length:0,md5:'',sha:'',name:'No valid application'};safe=true}}
 async function save(){
  if(busy||!board||!installed?.length)return;news=bad='';step('Saving the installed app',installed.length);
  try{const d=await region(F.APP,installed.length,true),sha=await F.sha256(d),name='NightHeron-installed-'+new Date().toISOString().slice(0,10)+'-'+short(sha)+'.bin';
   if(F.md5(d)!==installed.md5)throw Error('The copy does not match the chip. Save again.');
   // An interrupted write leaves a header with nothing sound behind it. That must not block the repair.
   try{await F.checkImage(d)}catch{saveFile(name.replace('.bin','-damaged.bin'),d,'application/octet-stream');installed.name='A damaged application';safe=true;say('What is on the board is damaged and cannot run. A raw copy went to Downloads; you can write a good build now.');return}
   installed.sha=sha;installed.name=known(sha);let where='';
   try{const r=await fetch('/lab/saved',{method:'POST',headers:{'X-NH-SHA256':sha,'X-NH-App':installed.name},body:d});if(!r.ok)throw 0;installed.copy=(await r.json()).id;where='NightHeron-Recovery in your home folder';await lists()}
   catch{saveFile(name,d,'application/octet-stream');where='your Downloads folder as '+name;keep={name:'Copy saved just now',detail:known(sha),data:d}}
   safe=true;say('Saved and checked: '+kb(d.length)+' in '+where+'.')
  }catch(e){if(transport)say(e.message,true)}finally{busy='';draw()}}
 async function choose(name,detail,get,sha){
  if(busy)return;news=bad='';step('Checking '+name);
  try{const got=await get(),data=got.data||await F.checkImage(got),mine=await F.sha256(data);
   if(sha&&mine!==sha)throw Error(name+' does not match its recorded SHA-256. It was not selected.');
   choice={name:got.name||name,detail:got.detail||detail,data,sha:mine,md5:F.md5(data)}}
  catch(e){choice=null;bad=e.message==='Failed to fetch'?'Could not download '+name+'. Check the internet connection.':e.message}
  finally{busy='';draw()}}
 async function write(){
  if(busy||missing().length||!choice)return;const c=choice;news=bad='';step('Checking the board again',c.data.length);let lock=null,wrote=false;
  try{
   if(!await layout())throw Error('The bootloader or partition table no longer reads as Night Heron\'s. Nothing was written.');
   if(installed.length&&await loader.flashMd5sum(F.APP,installed.length)!==installed.md5)throw Error('The board changed since it was read. Disconnect, connect and save again. Nothing was written.');
   if(await loader.flashMd5sum(F.APP,c.data.length)===c.md5){say('The board already holds exactly this build. Nothing was written.');return}
   try{lock=await navigator.wakeLock?.request('screen')}catch{}
   step('Writing. Leave the cable in',c.data.length);wrote=unfinished=true;installed={length:0,md5:'',sha:'',name:'An unfinished install'};
   await loader.writeFlash({fileArray:[{data:c.data,address:F.APP}],flashMode:'keep',flashFreq:'keep',flashSize:'keep',eraseAll:false,compress:true,reportProgress:(_,a,b)=>progress(c.data.length*a/b)});
   step('The chip is checking what it holds');
   if(await loader.flashMd5sum(F.APP,c.data.length)!==c.md5)throw Error('The chip does not hold what was sent.');
   if(!await layout())throw Error('The bootloader or partition table does not read back correctly.');
   unfinished=false;installed={length:c.data.length,md5:c.md5,sha:c.sha,name:c.name};safe=false;const x=[...saved,...builds].find(x=>x.sha===c.sha);if(x){installed.copy=x.id;safe=true}
   await restart();await drop();choice=null;say(c.name+' is on the Cardputer, checked by the chip itself. If the screen stays dark, switch it off and on. Then CONNECT USB.')
  }catch(e){if(transport)say(e.message+(wrote?' DO NOT rely on this install. Leave the cable in and press WRITE again, or choose your saved copy. If the board does not answer: unplug, hold G0, plug in, let go, connect. The copy you saved is safe.':''),true)}
  finally{try{await lock?.release()}catch{}busy='';draw()}}
 /* Leave download mode the way esptool does: clear the forced-download bit, then the watchdog if G0 was held. */
 async function restart(){leaving=true;
  try{if(loader.chip.CHIP_NAME==='ESP32-S3'){await loader.writeReg(0x6000812C,0,1);if(!(await loader.readReg(0x60004038)&8)){await loader.writeReg(0x600080B0,0x50D83AA1);await loader.writeReg(0x6000809C,2000);await loader.writeReg(0x60008098,0xD0000102);await loader.writeReg(0x600080B0,0);await delay(500);return}}}catch{}
  try{await transport.setRTS(true);await delay(100);await transport.setRTS(false)}catch{}}
 async function drop(){leaving=false;const t=transport;transport=loader=null;board=null;if(t)try{await Promise.race([t.disconnect(),delay(3000)])}catch{}controls()}
 async function release(){if(busy)return;step('Restarting the board');await restart();await drop();busy='';say('Board restarted. The Lab can connect to it again.')}
 function lost(device){if(leaving||transport?.device!==device)return;transport=loader=null;board=null;busy='';say(unfinished?'The cable came out during the write, so the app on the board is incomplete. Unplug, hold G0, plug in, let go of G0, connect, then write again. Your saved copy is safe.':'The board was unplugged.',true)}
 const row=(k,v,ok)=>{const x=el('div','datum');x.append(el('small','',k),el('b',ok===false?'warn':'',v));return x};
 const button=(text,go,cls='')=>{const b=el('button',cls,text);b.onclick=go;b.disabled=!!busy;return b};
 function option(name,detail,sha,get){const b=el('button','external build');const t=el('div');t.append(el('b','',name),el('small','',detail));const on=choice&&choice.sha===sha,here=installed?.sha===sha;b.append(t,el('span','',here?'ON THE BOARD':on?'CHOSEN':''));if(on)b.classList.add('chosen');b.setAttribute('aria-pressed',on?'true':'false');b.disabled=!!busy;b.onclick=()=>choose(name,detail,get,sha);return b}
 function draw(){controls();const root=$('flash');if(!root)return;const go=$('flash-go')?.value||'';root.replaceChildren();
  if(busy||news||bad){const p=el('section','panel flash-news'+(bad?' failed':''));p.setAttribute('role',bad?'alert':'status');p.append(el('b','',busy?busy+'…':bad||news));if(busy){const line=el('div','flash-line');const bar=el('progress');bar.id='flash-bar';if(total){bar.max=total;bar.value=done}bar.setAttribute('aria-label',busy);const pct=el('span','','');pct.id='flash-pct';line.append(bar,pct);p.append(line);if(total)setTimeout(()=>progress(done))}root.append(p)}
  const a=panel('1 / THE BOARD'),aa=el('div','actions');
  if(!('serial'in navigator))a.append(el('p','note warn','This browser cannot reach the USB port. Open the Lab in Chrome or Edge.'));
  else if(!board){aa.append(button('CONNECT BOARD',connectBoard,'primary'));a.append(aa,el('p','note','Plug the Cardputer into this Mac and pick it in the list. The Lab reads the battery first if it is connected, then lets go of the port. The Cardputer\'s screen goes dark while it is here.'))}
  else{const d=el('div','data');d.append(row('CHIP',board.chip+' / '+board.size),row('LAYOUT',board.layout?'NIGHT HERON':'NOT NIGHT HERON',board.layout),row('ON IT NOW',installed.name||'Not identified yet: save it to find out'),row('SIZE',installed.length?kb(installed.length):'—'));aa.append(button('RESTART AND LET GO',release));a.append(d,aa);aa.style.marginTop='12px'}
  const mv=voltage(),power=el('div','flash-battery');if(mv!==null)power.append(el('p','note'+(mv<=F.MIN_MV?' warn':''),'Battery '+mv+' mV, read over USB. '+(mv<=F.MIN_MV?'Charge it above '+F.MIN_MV+' mV first.':'Enough.')));
  else{const l=el('label'),c=el('input');c.type='checkbox';c.id='flash-battery';c.checked=trust;c.disabled=!!busy;c.onchange=()=>{trust=c.checked;draw()};l.append(c,document.createTextNode(' The Cardputer showed more than '+F.MIN_MV+' mV under SYSTEM.'));power.append(l)}a.append(power);root.append(a);
  const s=panel('2 / SAVE WHAT IS ON IT'),sa=el('div','actions');const sb=button('SAVE THE INSTALLED APP',save);sb.disabled=!board||!installed?.length||!!busy||safe;sa.append(sb);
  s.append(sa,el('p','note',safe&&installed?.length?'Safe: an exact copy is on this Mac'+(installed.copy?' ('+installed.copy+').':'.'):safe?'There is no working application on the board to save.':'Writing stays off until an exact copy is on this Mac. Keep that file to yourself: a build can hold your Wi-Fi password.'));root.append(s);
  const c=panel('3 / CHOOSE A BUILD');
  const group=(title,list,none)=>{c.append(el('p','eyebrow',title));if(!list.length)c.append(el('p','note',none));else{const g=el('div','builds');g.append(...list);c.append(g)}};
  group('BUILT ON THIS MAC',builds.map(b=>option('Build '+b.id,[b.commit&&'commit '+b.commit,b.branch,kb(b.size)].filter(Boolean).join(' / '),b.sha,()=>read('/lab/builds/'+b.id+'.bin'))),listed?'None yet. bash build-only.sh makes one.':'The Lab was opened without its server. Start it with Start Lab.command, or choose a file.');
  group('SAVED FROM THE BOARD',[...(keep?[option(keep.name,keep.detail,installed?.sha||'',async()=>keep)]:[]),...saved.map(b=>option('Copy '+b.id,[b.name||known(b.sha),kb(b.size)].join(' / '),b.sha,()=>read('/lab/saved/'+b.id+'.bin')))],'None yet.');
  group('PUBLISHED',F.PUBLISHED.map(p=>option(p.name,p.detail,p.sha,()=>read(p.url))),'');
  const f=el('input');f.type='file';f.id='flash-file';f.accept='.bin,.zip';f.disabled=!!busy;f.setAttribute('aria-label','Application file');f.onchange=async()=>{const x=f.files[0];if(x)await choose(x.name,'File from this Mac',async()=>F.openFile(x.name,new Uint8Array(await x.arrayBuffer())))};
  c.append(el('p','eyebrow','FROM A FILE'),f);const n=el('p','note','A .bin, or the cardputer-adv-candidate .zip from ');const link=el('a','','GitHub builds ↗');link.href='https://github.com/24gb86mgyr-cmd/Night-Heron/actions/workflows/night-heron-compatibility.yml';link.target='_blank';link.rel='noopener';const rel=el('a','','releases ↗');rel.href='https://github.com/24gb86mgyr-cmd/Night-Heron/releases';rel.target='_blank';rel.rel='noopener';n.append(link,document.createTextNode(' or '),rel);c.append(n);root.append(c);
  const w=panel('4 / WRITE'),m=missing();
  if(choice)w.append(el('p','flash-chosen',choice.name),el('p','note',[choice.detail,/ MB/.test(choice.detail)?'':kb(choice.data.length),'SHA-256 '+short(choice.sha)].filter(Boolean).join(' / ')));
  if(m.length&&!busy){const u=el('ul','flash-missing');for(const x of m)u.append(el('li','',x));w.append(u)}
  const r=el('div','barrow'),input=el('input');input.id='flash-go';input.placeholder='Type GO';input.maxLength=4;input.autocomplete='off';input.value=go;input.disabled=!!m.length||!!busy;input.setAttribute('aria-label','Type GO to allow writing');
  const b=button('WRITE AND CHECK',()=>{input.value='';write()},'primary');b.id='flash-write';const allow=()=>{b.disabled=!!busy||!!m.length||input.value.trim().toUpperCase()!=='GO'};input.oninput=allow;input.onkeydown=e=>{if(e.key==='Enter'&&!b.disabled)b.click()};allow();r.append(input,b);
  w.append(r,el('p','note','Only the app is replaced. Settings, saved networks, the bootloader and the C5 are left alone.'));root.append(w)}
 function render(main){const h=el('div','instrument-head'),t=el('div');t.append(el('p','eyebrow','OVER THIS MAC\'S USB PORT'),el('h1','','FLASH'),el('p','sub','Put a build on the Cardputer, or put the old one back.'));h.append(t);const root=el('div');root.id='flash';main.append(h,root);draw();if(!busy)lists()}
 addEventListener('beforeunload',e=>{if(busy)e.preventDefault()});
 return{render,holding:()=>!!transport||!!busy}
})();
