/* Read-only MQTT observation view, independent of serial commands. */
(() => {
 const el=id=>document.getElementById(id);
 const badge=el('mqtt-badge'),note=el('mqtt-note'),count=el('mqtt-count');
 if(!badge||!note||!count)return;
 let busy=false,observed=0;
 const show=(label,detail,live=false,n='—')=>{badge.textContent='MQTT / '+label;badge.classList.toggle('live',live);note.textContent=detail;count.textContent=n;};
 async function refresh(){
  if(busy||document.hidden)return;
  if(location.protocol!=='http:'||location.hostname!=='127.0.0.1'){show('NOT STARTED','Use Start Fabric.command on the Mac.');return;}
  busy=true;const ac=new AbortController();const timer=setTimeout(()=>ac.abort(),4000);
  try{
   const r=await fetch('/api/mqtt/status',{cache:'no-store',signal:ac.signal});
   if(!r.ok)throw Error('unavailable');
   const v=await r.json();if(v.schema!==1)throw Error('schema');
   const o=v.observation;
   if(v.broker==='CONNECTED'&&v.delivery==='VERIFIED'&&o&&Number.isFinite(o.observed_at)&&Date.now()-o.observed_at*1000<=65000&&Date.now()-o.observed_at*1000>=-2000){
    observed=Date.now();show('VERIFIED','C5 '+o.state+' · '+o.endpoint+(Number.isFinite(o.rtt_ms)?' · '+o.rtt_ms+' ms':'')+' · '+new Date(o.observed_at*1000).toLocaleTimeString(),true,String(v.history.length));
   }else{observed=0;show(v.broker==='NOT STARTED'?'NOT STARTED':v.delivery==='STALE'?'STALE':'WAITING','No fresh MQTT observation. Independent C5 status remains separate.',false,String(Array.isArray(v.history)?v.history.length:0));}
  }catch{observed=0;show('UNKNOWN','Fabric API unavailable; ordinary USB Lab remains usable.');}
  finally{clearTimeout(timer);busy=false;}
 }
 void refresh();setInterval(()=>{if(observed&&Date.now()-observed>10000){observed=0;show('STALE','Refresh pending.');}void refresh();},5000);
})();
