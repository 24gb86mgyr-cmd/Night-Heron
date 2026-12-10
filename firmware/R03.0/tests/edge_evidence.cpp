#include "../src/C5Peer.h"
#include "../src/EdgeEvidence.h"
#include <cassert>
#include <cstdio>
int main(){
 NH::C5Peer p;const char* version="ESP32-C5 BRIDGE VERSION: v6.7-bridge-safe-candidate\nTCP: 2323\n";
 assert(!p.observe(version,5,false));assert(p.observe(version,10,true)&&p.fresh(10)&&!strcmp(p.state(10),"KNOWN V6.7"));assert(!p.fresh(300011));assert(!p.observe("PONG\n",20,true));assert(!p.observe("ESP32-C5 BRIDGE VERSION: v1\nESP32-C5 BRIDGE VERSION: v2\n",20,true));assert(p.observe("ESP32-C5 BRIDGE VERSION: v7.0\n",0xfffffff0u,true)&&p.fresh(20));p.invalidate();assert(!p.fresh(20));
 NH::EvidenceJournal j;NH::EvidenceSample s;assert(!j.pageRow(1,0));s.ms=1;assert(j.sample(s));s.ms=200;assert(!j.sample(s));s.ms=251;s.flags=NH::GnssLive;assert(j.sample(s));s.ms=300;assert(!j.sample(s));s.ms=5251;assert(j.sample(s));
 for(unsigned i=0;i<70;++i){s.ms+=5000;s.packets=i;assert(j.sample(s));}
 assert(j.count==64&&j.dropped==9&&j.at(0).seq==10);j.capture();auto g=j.generation;assert(j.pages()==8&&j.pageRow(1,0)->seq==10&&j.pageRow(8,7)->seq==73);
 s.ms+=5000;assert(j.sample(s));assert(j.pageRow(1,0)->seq==10&&j.generation==g&&j.frozenDropped==9);j.capture();assert(j.generation!=g&&j.pageRow(1,0)->seq==11);assert(!j.pageRow(0,0)&&!j.pageRow(9,0)&&!j.pageRow(1,8));unsigned page=0;assert(NH::evidencePage("8",page)&&page==8);assert(!NH::evidencePage("01",page)&&!NH::evidencePage("9",page)&&!NH::evidencePage("",page));s.ms=0;assert(!j.sample(s));
 puts("PASS peer identity, stale/wrap, journal sampling, frozen pages, generation and bounds");
}
