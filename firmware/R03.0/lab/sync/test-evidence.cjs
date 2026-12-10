'use strict';
const assert=require('node:assert/strict'), E=require('./evidence-core.js');
const fixture=rows=>JSON.stringify({source:'CLI4 USB',history:rows.map(([cmd,body,time])=>({cmd,body,time}))});
const a=E.parse(fixture([['POWER','1',1],['POWER','2',2],['STATUS','ok',3],['BUILD','x',4]])),b=E.parse(fixture([['POWER','3',5],['STATUS','ok',6],['GPS STATUS','none',7]]));
assert.deepEqual(Object.fromEntries(E.compare(a,b).map(r=>[r.cmd,r.state])),{BUILD:'MISSING','GPS STATUS':'ADDED',POWER:'CHANGED',STATUS:'UNCHANGED'});
assert.equal(E.latest(a).get('POWER').body,'2');assert.deepEqual(E.summary(a),{count:4,commands:3,first:1,last:4});
for(const bad of ['{}','bad',fixture([['X','x',-1]]),fixture([['X','x'.repeat(32769),1]]),fixture(Array.from({length:181},()=>['X','x',1]))])assert.throws(()=>E.parse(bad));
console.log('Evidence core: PASS');
