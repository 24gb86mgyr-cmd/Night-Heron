// ZIGBEE/THREAD card layout and text (src/MeshDisplay.h). Covers the defects in HERON's
// 21 Dec photos: Thread-tab rows drawn on top of each other, a cut-off energy-timeout notice,
// and a Zigbee job result shown on the Thread tab.
#include "../src/MeshDisplay.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <initializer_list>
using namespace NH::Mesh::Display;

int main(){
 // Rows: at least one glyph height plus 2 px apart, last row clear of the footer rule.
 for(int i=1;i<6;++i)assert(ROW[i]-ROW[i-1]>=GLYPH_H+2);
 assert(ROW[5]+GLYPH_H<FOOTER_TOP&&rowsClear());
 // The old Thread-tab positions (66, 78) against the job/firmware rows (73, 85) were 7 px apart.
 assert(73-66<GLYPH_H&&85-78<GLYPH_H);

 assert(protoOf("zb.energy")=='z'&&protoOf("th.scan")=='t'&&protoOf("mesh.caps")==0&&protoOf(nullptr)==0&&protoOf("zb")==0);
 char l[16];opLabel("zb.energy",l,sizeof l);assert(!strcmp(l,"ENERGY"));opLabel("th.scan",l,sizeof l);assert(!strcmp(l,"SCAN"));
 opLabel("custom",l,sizeof l);assert(!strcmp(l,"CUSTOM"));opLabel(nullptr,l,sizeof l);assert(!strcmp(l,""));

 // The photographed notice was "zb.energy TIMEOUT deadline reached; no" -- cut at the screen edge.
 // C5 detail text from firmware/c5 nh_jobs.c.
 char s[44];
 jobSummary("zb.energy","TIMEOUT",0,"deadline reached; no result",s,sizeof s);
 assert(strlen(s)<=size_t(LINE_CHARS));assert(!strncmp(s,"ENERGY TIMEOUT 0 REC / deadline reached",39-1));
 jobSummary("zb.scan","OK",3,"",s,sizeof s);assert(!strcmp(s,"SCAN OK 3 REC"));
 jobSummary("th.energy","TIMEOUT",12,"deadline reached; partial results",s,sizeof s);assert(strlen(s)<=size_t(LINE_CHARS)&&!strncmp(s,"ENERGY TIMEOUT 12 REC / ",24));
 jobSummary("zb.scan",nullptr,0,nullptr,s,sizeof s);assert(!strcmp(s,"SCAN ? 0 REC"));
 char tiny[10];jobSummary("zb.energy","TIMEOUT",4294967295u,"x",tiny,sizeof tiny);assert(strlen(tiny)==9);
 // Every summary fits, whatever the inputs.
 const char* codes[]={"OK","TIMEOUT","CANCELLED","0x0003","FAILED_LONGER"};
 for(const char* op:{"zb.scan","zb.energy","th.scan","th.energy"})for(const char* c:codes)for(uint32_t r:{0u,7u,4294967295u}){jobSummary(op,c,r,"a long detail that will not fit on one Cardputer line at all",s,sizeof s);assert(strlen(s)<=size_t(LINE_CHARS));}

 // Last results: only finished jobs of known kinds, per stack; nothing until one has run.
 JobMemory m;char out[48];
 assert(!m.summary(false,out,sizeof out)&&!out[0]&&!m.summary(true,out,sizeof out));
 m.record("zb.energy","TIMEOUT",0);
 assert(m.summary(false,out,sizeof out)&&!strcmp(out,"SCAN -- / ENERGY TIMEOUT 0"));
 assert(!m.summary(true,out,sizeof out));                    // a Zigbee result never appears on the Thread tab
 m.record("zb.scan","OK",3);assert(m.summary(false,out,sizeof out)&&!strcmp(out,"SCAN OK 3 / ENERGY TIMEOUT 0"));
 m.record("zb.form","TIMEOUT",0);m.record("zb.scan","",9);m.record(nullptr,"OK",1);   // ignored
 assert(m.summary(false,out,sizeof out)&&!strcmp(out,"SCAN OK 3 / ENERGY TIMEOUT 0"));
 m.record("th.scan","OK",2);assert(m.summary(true,out,sizeof out)&&!strcmp(out,"SCAN OK 2 / ENERGY --"));
 m.record("zb.energy","OK",16);assert(m.summary(false,out,sizeof out)&&!strcmp(out,"SCAN OK 3 / ENERGY OK 16"));
 m.record("zb.scan","CANCELLED",4294967295u);m.record("zb.energy","TIMEOUT",4294967295u);
 assert(m.summary(false,out,sizeof out)&&strlen(out)<=size_t(LINE_CHARS));
 m.clear();assert(!m.summary(false,out,sizeof out)&&!m.summary(true,out,sizeof out));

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
 JobMemory g;g.record("zb.form","TIMEOUT",0,"x");assert(!g.summary(false,out,sizeof out));
 puts("PASS MESH display: rows clear, notices fit 38 chars, per-stack last SCAN/ENERGY results, stalled FORM rule");
}
