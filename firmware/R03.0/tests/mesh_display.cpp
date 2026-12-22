// ZIGBEE/THREAD card text (src/MeshDisplay.h). Covers two defects in HERON's 21 Dec photos: a cut-off
// energy-timeout notice and a Zigbee job result shown on the Thread tab. The third, rows drawn on top
// of each other, is covered for every screen by tests/screens.
#include "../src/MeshDisplay.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <initializer_list>
using namespace NH::Mesh::Display;

int main(){
 assert(protoOf("zb.energy")=='z'&&protoOf("th.scan")=='t'&&protoOf("mesh.caps")==0&&protoOf(nullptr)==0&&protoOf("zb")==0);
 char l[16];opLabel("zb.energy",l,sizeof l);assert(!strcmp(l,"ENERGY"));opLabel("th.scan",l,sizeof l);assert(!strcmp(l,"SCAN"));
 opLabel("custom",l,sizeof l);assert(!strcmp(l,"CUSTOM"));opLabel(nullptr,l,sizeof l);assert(!strcmp(l,""));

 // The photographed notice was "zb.energy TIMEOUT deadline reached; no" -- cut at the screen edge.
 // C5 detail text from firmware/c5 nh_jobs.c.
 char s[44];
 jobSummary("zb.energy","TIMEOUT",0,"deadline reached; no result",s,sizeof s);
 assert(!strcmp(s,"ENERGY TIMEOUT 0 REC"));   // one row: the outcome is whole; the detail stays in ZT STATUS
 char wide[64];jobSummary("zb.energy","TIMEOUT",0,"deadline reached; no result",wide,sizeof wide,63);assert(!strcmp(wide,"ENERGY TIMEOUT 0 REC / deadline reached; no result"));
 jobSummary("zb.scan","OK",3,"",s,sizeof s);assert(!strcmp(s,"SCAN OK 3 REC"));
 jobSummary("th.energy","TIMEOUT",12,"deadline reached; partial results",s,sizeof s);assert(!strcmp(s,"ENERGY TIMEOUT 12 REC"));
 jobSummary("zb.scan",nullptr,0,nullptr,s,sizeof s);assert(!strcmp(s,"SCAN ? 0 REC"));
 char tiny[10];jobSummary("zb.energy","TIMEOUT",4294967295u,"x",tiny,sizeof tiny);assert(strlen(tiny)==9);
 // Every summary fits, whatever the inputs.
 const char* codes[]={"OK","TIMEOUT","CANCELLED","0x0003","FAILED_LONGER"};
 for(const char* op:{"zb.scan","zb.energy","th.scan","th.energy"})for(const char* c:codes)for(uint32_t r:{0u,7u,4294967295u}){jobSummary(op,c,r,"a long detail that will not fit on one Cardputer line at all",s,sizeof s);assert(strlen(s)<=COLS);}

 // Last results: only finished jobs of known kinds, one labelled row each, nothing until one has run.
 JobMemory m;char out[32];auto row=[&](const LastJob& j){JobMemory::brief(j,out,sizeof out);return out;};
 assert(!strcmp(row(m.zbScan),"NOT RUN")&&!strcmp(row(m.thEnergy),"NOT RUN"));
 m.record("zb.energy","TIMEOUT",0);assert(!strcmp(row(m.zbEnergy),"TIMEOUT 0")&&!strcmp(row(m.zbScan),"NOT RUN"));
 assert(!m.thEnergy.seen&&!m.thScan.seen);                   // a Zigbee result never appears on the Thread tab
 m.record("zb.scan","OK",3);m.record("zb.form","TIMEOUT",0);m.record("zb.scan","",9);m.record(nullptr,"OK",1);m.record("zb.other","OK",4); // the last three are ignored
 assert(!strcmp(row(m.zbScan),"OK 3")&&!strcmp(row(m.zbEnergy),"TIMEOUT 0"));
 m.record("th.scan","OK",2);assert(!strcmp(row(m.thScan),"OK 2")&&!m.thEnergy.seen);
 m.record("zb.scan","CANCELLED",99999);assert(strlen("Last scan")+1+strlen(row(m.zbScan))<=COLS+3);
 m.clear();assert(!m.zbScan.seen&&!m.thScan.seen);

 // Stalled formation (ARGUS rule): forming + last zb.form TIMEOUT + same boot. Nothing else.
 JobMemory f;
 assert(!f.formStalled("forming","6e2291ef"));                          // no FORM result yet
 f.record("zb.form","TIMEOUT",0,"6e2291ef");
 assert(f.formStalled("forming","6e2291ef"));
 assert(!f.formStalled("formed","6e2291ef")&&!f.formStalled("none","6e2291ef")); // stack finished or gave up
 assert(!f.formStalled("forming","a1b2c3d4"));                          // FORM result from another boot
 assert(!f.formStalled("forming","")&&!f.formStalled(nullptr,"6e2291ef"));
 f.record("zb.form","OK",0,"6e2291ef");assert(!f.formStalled("forming","6e2291ef"));   // last FORM succeeded
 f.record("zb.form","PARTIAL",0,"6e2291ef");assert(!f.formStalled("forming","6e2291ef"));
 f.record("zb.form","TIMEOUT",0,"6e2291ef");f.clear();assert(!f.formStalled("forming","6e2291ef")); // C5 restarted
 // FORM results never show up as SCAN/ENERGY outcomes.
 JobMemory g;g.record("zb.form","TIMEOUT",0,"x");assert(!g.zbScan.seen&&!g.zbEnergy.seen);
 puts("PASS MESH display: one-row notices, per-stack last SCAN/ENERGY results, stalled FORM rule");
}
