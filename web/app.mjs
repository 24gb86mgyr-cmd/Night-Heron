import {FIXTURE,tapeParser,lineReader} from './core.mjs';
const $=id=>document.getElementById(id);
let data=FIXTURE.slice(),source="Local fixture",selected="SPY",sortKey="order",ascending=true;
const number=n=>n.toLocaleString("en-US",{minimumFractionDigits:2,maximumFractionDigits:2});
const percent=n=>(n>0?"+":"")+n.toFixed(2)+"%";
const polarity=n=>n>0?"positive":n<0?"negative":"";
function render(){
 const filter=$("filter").value.trim().toUpperCase();
 let rows=data.filter(q=>q.symbol.includes(filter));
 if(sortKey!=="order")rows.sort((a,b)=>(typeof a[sortKey]==="string"?a[sortKey].localeCompare(b[sortKey]):a[sortKey]-b[sortKey])*(ascending?1:-1));
 $("quotes").replaceChildren();
 for(const q of rows){
  const tr=document.createElement("tr");if(q.symbol===selected)tr.className="selected";
  const td=document.createElement("td"),button=document.createElement("button");
  button.textContent=q.symbol;button.setAttribute("aria-pressed",String(q.symbol===selected));button.addEventListener("click",()=>{selected=q.symbol;render();$("quotes").querySelector('[aria-pressed="true"]')?.focus();});td.append(button);tr.append(td);
  for(const [v,cls] of [[number(q.price),""],[percent(q.change),polarity(q.change)]]){const cell=document.createElement("td");cell.textContent=v;cell.className=cls;tr.append(cell);}
  $("quotes").append(tr);
 }
 $("count").textContent=rows.length+" / "+data.length+" instruments · DEMO";
 $("source").textContent=source.toUpperCase();
 const q=data.find(x=>x.symbol===selected)||data[0];
 if(q){selected=q.symbol;$("symbol").textContent=q.symbol;$("price").textContent=number(q.price);$("change").textContent=percent(q.change);$("change").className="movement "+polarity(q.change);}
 $("detail-source").textContent=source;
}
$("filter").addEventListener("input",render);
$("reset").addEventListener("click",()=>{data=FIXTURE.slice();source="Local fixture";selected=data[0].symbol;$("filter").value="";sortKey="order";render();});
document.querySelectorAll("[data-sort]").forEach(b=>b.addEventListener("click",()=>{const k=b.dataset.sort;ascending=sortKey===k?!ascending:true;sortKey=k;document.querySelectorAll("th").forEach(th=>th.removeAttribute("aria-sort"));b.closest("th").setAttribute("aria-sort",ascending?"ascending":"descending");render();}));
function view(name){document.querySelectorAll(".view").forEach(s=>s.hidden=s.id!==name);document.querySelectorAll("[data-view]").forEach(b=>b.setAttribute("aria-pressed",String(b.dataset.view===name)));}
document.querySelectorAll("[data-view]").forEach(b=>b.addEventListener("click",()=>view(b.dataset.view)));
document.addEventListener("keydown",e=>{if(e.altKey||e.ctrlKey||e.metaKey||e.shiftKey||/INPUT|TEXTAREA/.test(e.target.tagName))return;const v={F1:"market",F2:"device",F3:"notes"}[e.key];if(v){e.preventDefault();view(v);}});
let port=null,reader=null,readTask=null,writer=null,busy=false,closing=false,transcript=[];
function log(s){transcript.push(s.slice(0,300));if(transcript.length>150)transcript.shift();$("log").textContent=transcript.join("\n");$("log").scrollTop=$("log").scrollHeight;}
function controls(message){$("serial-status").textContent=message;$("connection").textContent=port&&writer&&!closing?"USB CONNECTED":"DEVICE OFFLINE";$("connect").disabled=busy||!!port||!("serial" in navigator);$("disconnect").disabled=busy||!port;document.querySelectorAll("[data-command]").forEach(b=>b.disabled=busy||!writer||closing);}
async function closePort(message="Disconnected."){
 if(closing)return;closing=true;busy=true;controls("Closing device session…");
 try{if(reader)await reader.cancel();}catch(e){log("Read cancel: "+e.message);}
 try{if(readTask)await readTask;}catch(e){log("Read close: "+e.message);}
 try{if(writer)writer.releaseLock();}catch(e){log("Write close: "+e.message);}
 writer=null;reader=null;readTask=null;
 try{if(port)await port.close();}catch(e){log("Port close: "+e.message);}
 port=null;closing=false;busy=false;
 if(source==="USB demo snapshot"){source="USB demo snapshot (cached)";render();}
 controls(message);
}
$("connect").addEventListener("click",async()=>{
 if(busy||port)return;busy=true;controls("Choose the Cardputer USB port…");
 try{
  port=await navigator.serial.requestPort();await port.open({baudRate:115200});
  reader=port.readable.getReader();writer=port.writable.getWriter();
  const parse=tapeParser(snapshot=>{data=snapshot;source="USB demo snapshot";if(!data.some(q=>q.symbol===selected))selected=data[0].symbol;render();log("[complete DEMO tape accepted]");});
  const feed=lineReader(line=>{log(line);parse(line);});
  const decoder=new TextDecoder();const active=reader;
  readTask=(async()=>{try{while(!closing){const {value,done}=await active.read();if(done)break;if(value)feed(decoder.decode(value,{stream:true}));}}catch(e){log("Read: "+e.message);}finally{active.releaseLock();reader=null;if(!closing)setTimeout(()=>{if(port&&!closing)void closePort("Device session ended.");},0);}})();
  busy=false;controls("Port open. Send PING to check firmware response.");log("[USB port opened; firmware not yet identified]");
 }catch(e){log("Connect: "+e.message);await closePort("Connection not established: "+e.message);}
});
$("disconnect").addEventListener("click",()=>void closePort());
document.querySelectorAll("[data-command]").forEach(b=>b.addEventListener("click",async()=>{if(!writer||busy||closing)return;busy=true;controls("Sending "+b.dataset.command+"…");try{await writer.write(new TextEncoder().encode(b.dataset.command+"\n"));log("> "+b.dataset.command);}catch(e){log("Write: "+e.message);}finally{busy=false;controls(port?"Port open; inspect response.":"Disconnected.");}}));
$("clear").addEventListener("click",()=>{transcript=[];$("log").textContent="";});
if("serial" in navigator)controls("Not connected.");else controls("Web Serial unavailable. Open localhost in Chrome or Edge.");
render();
