'use strict';
/* Facts and checks for the FLASH page, with no browser or USB in them. Same rules and the same pinned files as
   update-app.sh: test_flasher.py compares the two, so they cannot drift apart unnoticed. */
const FlashCore=(function(){
 const APP=0x10000, LIMIT=0x400000, MIN_MV=3900;
 const BOOT={at:0,size:19984,sha:'11e0d446204ff66d7fa903f50b3db73d07ac4b504832e2a7435f2d55b6d3d588'};
 const PART={at:0x8000,size:3072,sha:'1b3c270cd085273aa710c0542405906d2908eebee331cb012a1ddf2dc79fac71'};
 const PAGES='https://24gb86mgyr-cmd.github.io/Night-Heron/';
 // The published builds, pinned by web-flasher/SHA256SUMS and web-flasher/nh-1.0/SHA256SUMS.
 const PUBLISHED=[
  {name:'NH-1.1 / 14 December',detail:'R03.5.2 PHOSPHOR, the original neon look',url:PAGES+'nh-1.1/NightHeron-ADV-Unified-R03.5.2-Phosphor.bin',sha:'999f981b5fa13827dc619b4481413ad64fd08d4fb55078cef43625abd37c843f'},
  {name:'NH-1.0 / 9 December',detail:'R03.0 SYNC, the first release',url:PAGES+'nh-1.0/NightHeron-ADV-Unified-R03.0-Sync.bin',sha:'0866ba4063675446707cb700b74bc3705aa3e3491b183d148a7aad997ccf4728'}];
 const hex=b=>Array.from(b,v=>v.toString(16).padStart(2,'0')).join('');
 const u32=(d,o)=>(d[o]|d[o+1]<<8|d[o+2]<<16|d[o+3]<<24)>>>0;
 async function sha256(bytes){return hex(new Uint8Array(await crypto.subtle.digest('SHA-256',bytes)))}
 // The chip reports MD5 of its own flash; the browser has no MD5, so here it is (RFC 1321).
 const S=[7,12,17,22,5,9,14,20,4,11,16,23,6,10,15,21],K=Int32Array.from({length:64},(_,i)=>Math.floor(Math.abs(Math.sin(i+1))*4294967296)|0);
 function md5(bytes){
  const n=bytes.length,total=((n+8>>>6)+1)*64,tail=new Uint8Array(total-(n&~63)),full=n&~63;
  tail.set(bytes.subarray(full));tail[n-full]=0x80;const v=new DataView(tail.buffer);
  v.setUint32(tail.length-8,(n<<3)>>>0,true);v.setUint32(tail.length-4,Math.floor(n/536870912),true);
  let a=0x67452301,b=0xefcdab89|0,c=0x98badcfe|0,d=0x10325476;const m=new Int32Array(16);
  const block=(src,o)=>{for(let i=0;i<16;i++,o+=4)m[i]=src[o]|src[o+1]<<8|src[o+2]<<16|src[o+3]<<24;
   let w=a,x=b,y=c,z=d;
   for(let i=0;i<64;i++){let f,g;if(i<16){f=x&y|~x&z;g=i}else if(i<32){f=z&x|~z&y;g=(5*i+1)&15}else if(i<48){f=x^y^z;g=(3*i+5)&15}else{f=y^(x|~z);g=(7*i)&15}
    const t=w+f+K[i]+m[g]|0,s=S[(i>>4)*4+(i&3)];w=z;z=y;y=x;x=x+(t<<s|t>>>32-s)|0}
   a=a+w|0;b=b+x|0;c=c+y|0;d=d+z|0};
  for(let o=0;o<full;o+=64)block(bytes,o);for(let o=0;o<tail.length;o+=64)block(tail,o);
  const out=new Uint8Array(16),dv=new DataView(out.buffer);[a,b,c,d].forEach((q,i)=>dv.setInt32(i*4,q,true));return hex(out)}
 /* Length of the ESP32-S3 application at the start of data. Returns null when data ends before its last segment
    header, so a caller can read more. */
 function imageLength(d){
  if(d.length<24)return null;
  if(d[0]!==0xE9)throw Error('This is not an application image.');
  if(d[1]<1||d[1]>16)throw Error('The image header is damaged.');
  if((d[12]|d[13]<<8)!==9)throw Error('This image is for another chip, not the Cardputer\'s ESP32-S3.');
  let off=24;for(let i=0;i<d[1];i++){if(off+8>LIMIT)throw Error('The image is larger than the app area.');if(off+8>d.length)return null;off+=8+u32(d,off+4)}
  const n=off+(15-off%16)+1+(d[23]===1?32:0);if(n>LIMIT)throw Error('The image is larger than the app area.');return n}
 /* Full check: segments, checksum byte and appended SHA-256. Returns the exact application bytes. */
 async function checkImage(d){
  const n=imageLength(d);if(n===null||n>d.length)throw Error('The image is cut short.');
  let off=24,x=0xEF;for(let i=0;i<d[1];i++){const size=u32(d,off+4);off+=8;for(let e=off+size;off<e;off++)x^=d[off]}
  const pos=off+(15-off%16);if(d[pos]!==x)throw Error('The image checksum is wrong. Do not install this file.');
  if(d[23]===1&&await sha256(d.subarray(0,pos+1))!==hex(d.subarray(pos+1,pos+33)))throw Error('The image SHA-256 is wrong. Do not install this file.');
  return d.slice(0,n)}
 /* Files of a .zip, as GitHub hands out CI builds. */
 async function unzip(d){
  const v=new DataView(d.buffer,d.byteOffset,d.length);let e=d.length-22;while(e>=0&&v.getUint32(e,true)!==0x06054b50)e--;
  if(e<0)throw Error('This .zip is damaged.');
  const out=new Map();let p=v.getUint32(e+16,true);
  for(let i=v.getUint16(e+10,true);i>0;i--){
   if(p+46>d.length||v.getUint32(p,true)!==0x02014b50)throw Error('This .zip is damaged.');
   const method=v.getUint16(p+10,true),packed=v.getUint32(p+20,true),size=v.getUint32(p+24,true),nl=v.getUint16(p+28,true),at=v.getUint32(p+42,true);
   const name=new TextDecoder().decode(d.subarray(p+46,p+46+nl));p+=46+nl+v.getUint16(p+30,true)+v.getUint16(p+32,true);
   if(name.endsWith('/')||size>LIMIT*2)continue;
   const from=at+30+v.getUint16(at+26,true)+v.getUint16(at+28,true),raw=d.subarray(from,from+packed);let data=raw;
   if(method===8)data=new Uint8Array(await new Response(new Blob([raw]).stream().pipeThrough(new DecompressionStream('deflate-raw'))).arrayBuffer());
   else if(method!==0)throw Error('This .zip uses an unknown compression.');
   if(data.length!==size)throw Error('This .zip is damaged.');out.set(name,data)}
  return out}
 const isApp=n=>/^NightHeron-ADV-[\w.-]+\.bin$/.test(n.split('/').pop());
 /* The application in a dropped .bin or CI .zip, checked against its SHA256SUMS when the zip has one. */
 async function openFile(name,d){
  if(!(d[0]===0x50&&d[1]===0x4b))return{name,detail:'File from this Mac',data:await checkImage(d)};
  const files=await unzip(d),apps=[...files.keys()].filter(isApp).sort();if(!apps.length)throw Error('No Night Heron application in this .zip.');
  const path=apps[apps.length-1],dir=path.slice(0,path.lastIndexOf('/')+1),text=n=>files.has(dir+n)?new TextDecoder().decode(files.get(dir+n)):'';
  const data=await checkImage(files.get(path)),sha=await sha256(files.get(path)),row=text('SHA256SUMS').split('\n').map(l=>l.trim().split(/\s+/)).find(r=>r[1]===path.split('/').pop());
  if(row&&row[0].toLowerCase()!==sha)throw Error('The application does not match the SHA256SUMS beside it.');
  const commit=(text('BUILD-INFO.txt').match(/^commit: ([0-9a-f]{7})/m)||[])[1];
  return{name:commit?'Build of commit '+commit:name,detail:(dir.replace(/\/$/,'')||name)+(row?' / SHA256SUMS OK':''),data}}
 return{APP,LIMIT,MIN_MV,BOOT,PART,PUBLISHED,hex,sha256,md5,imageLength,checkImage,unzip,openFile}
})();
if(typeof module!=='undefined')module.exports=FlashCore;
