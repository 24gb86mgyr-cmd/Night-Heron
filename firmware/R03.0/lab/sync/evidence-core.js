'use strict';
const Evidence=(function coreFactory(){
 const LIMIT=40*1024*1024,MAX_RECORDS=180,MAX_BODY=32768;
 const validTime=t=>Number.isSafeInteger(t)&&t>=0&&t<=8640000000000000;
 function parse(text){
  if(typeof text!=='string'||text.length>LIMIT)throw Error('Session exceeds import limit.');
  let x;try{x=JSON.parse(text)}catch{throw Error('Invalid JSON session.')}
  if(!x||x.source!=='CLI4 USB'||(x.schema!==undefined&&x.schema!==1)||!Array.isArray(x.history)||x.history.length>MAX_RECORDS)throw Error('Unsupported session format or record limit.');
  const history=x.history.map((r,i)=>{if(!r||typeof r.cmd!=='string'||!r.cmd.trim()||r.cmd.length>128||typeof r.body!=='string'||r.body.length>MAX_BODY||!validTime(r.time))throw Error('Invalid observation '+(i+1));return {cmd:r.cmd,body:r.body,time:r.time}});
  let handshake=null;
  if(x.handshake!==undefined){const h=x.handshake;if(!h||typeof h.version!=='string'||typeof h.contract!=='string'||h.version.length>MAX_BODY||h.contract.length>MAX_BODY)throw Error('Invalid handshake metadata.');handshake={version:h.version,contract:h.contract}}
  return {source:x.source,exported:typeof x.exported==='string'&&x.exported.length<=64?x.exported:null,history,handshake};
 }
 function latest(session){const m=new Map();for(const r of session.history)m.set(r.cmd,r);return m}
 function compare(a,b){const x=latest(a),y=latest(b);return [...new Set([...x.keys(),...y.keys()])].sort().map(cmd=>{const before=x.get(cmd)||null,after=y.get(cmd)||null;return {cmd,before,after,state:!before?'ADDED':!after?'MISSING':before.body===after.body?'UNCHANGED':'CHANGED'}})}
 function summary(s){const h=s.history;return {count:h.length,commands:latest(s).size,first:h.length?Math.min(...h.map(r=>r.time)):null,last:h.length?Math.max(...h.map(r=>r.time)):null}}
 function compatibility(s,expected){
  const m=latest(s),version=s.handshake?.version||m.get('VERSION')?.body||'',contract=s.handshake?.contract||m.get('LAB CONTRACT')?.body||'';
  const v=version.split(/\r?\n/).find(l=>/^Night Heron ADV R\d[^\r\n]*\/ CLI4$/.test(l))||null;
  const lines=contract.split(/\r?\n/),ids=lines.filter(l=>l.startsWith('CONTRACT=')).map(l=>l.slice(9)),id=ids.length===1&&/^[a-f0-9]{16}$/.test(ids[0])?ids[0]:null;
  const ordered=expected.modules.map((m,i)=>String(i+1).padStart(2,'0')+'|'+m[0]+'|'+m[1]),moduleLines=lines.filter(l=>/^\d{2}\|/.test(l));
  const matches=id===expected.id&&ordered.length===moduleLines.length&&ordered.every((l,i)=>moduleLines[i]===l);
  const state=!v?'UNKNOWN':!contract?'LEGACY / NO CONTRACT':matches?'MATCH':contract?'MISMATCH':'UNKNOWN';
  return {state,version:v,contractId:id};
 }
 return Object.freeze({LIMIT,parse,latest,compare,summary,compatibility});
})();
if(typeof module!=='undefined')module.exports=Evidence;
