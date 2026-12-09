from pathlib import Path
import json,hashlib,sys
root=Path(__file__).resolve().parents[1]
c=json.loads((root/'contract/lab.json').read_text()); cid=c.pop('id'); assert hashlib.sha256(json.dumps(c,sort_keys=True,separators=(',',':')).encode()).hexdigest()[:16]==cid
c['id']=cid
j=lambda s:json.dumps(s,ensure_ascii=True)
lines=['#pragma once','#include <stdint.h>','namespace NHLab {','constexpr char ID[]='+j(cid)+';','constexpr char VERSION[]='+j(c['firmware'])+';','constexpr uint16_t rgb(unsigned r,unsigned g,unsigned b){return uint16_t(((r&248)<<8)|((g&252)<<3)|(b>>3));}']
for k,v in c['palette'].items():
 r,g,b=bytes.fromhex(v[1:]);lines.append(f'constexpr uint16_t {k.upper()}=rgb({r},{g},{b});')
lines+=['struct Module {const char* id;const char* title;};','constexpr Module modules[]={']+[' {'+j(s[0])+','+j(s[1])+'},' for s in c['modules']]+['};','constexpr unsigned COUNT=sizeof(modules)/sizeof(modules[0]);','}']
css=':root{'+''.join('--'+k+':'+v+';' for k,v in c['palette'].items())+'}\n'
outputs={root/'lab/sync/contract.css':css,root/'src/LabContract.h':'\n'.join(lines)+'\n',root/'lab/sync/contract.js':'const NH_CONTRACT='+j(c)+';\n',root/'lab/sync/contract.json':json.dumps(c,indent=2)+'\n'}
for p,v in outputs.items():
 if '--check' in sys.argv: assert p.read_text()==v, str(p)+' differs'
 else: p.parent.mkdir(parents=True,exist_ok=True);p.write_text(v)
