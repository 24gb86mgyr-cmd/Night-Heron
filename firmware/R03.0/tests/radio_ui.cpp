#include "../src/RadioPolicy.h"
#include <cassert>
#include <initializer_list>
#include <cstdio>
int main(){using namespace NH;assert(radioPageMove(RadioPage::Receive,-1)==RadioPage::Test);assert(radioPageMove(RadioPage::Test,1)==RadioPage::Receive);assert(radioPageMove(RadioPage::Receive,1)==RadioPage::Position);assert(remainingSeconds(100,100,RADIO_RX_MS)==120);assert(remainingSeconds(119101,100,RADIO_RX_MS)==1);assert(remainingSeconds(120100,100,RADIO_RX_MS)==0);assert(remainingSeconds(5,UINT32_MAX-4,1000)==1);RadioProfile p;assert(p.preamble()==8);assert(p.parse("906875 250 11 5 2B")&&p.meshLongFast()&&p.preamble()==16&&!p.txProfile());assert(p.parse("915000 500 9 7 2B")&&!p.txProfile());
 // txBlock() must agree with txProfile() everywhere and fit one 23-column row.
 for(unsigned khz:{868000u,902000u,902500u,915000u,922500u,923000u})for(unsigned bw:{125u,250u,500u})for(unsigned sf=7;sf<=12;++sf)for(unsigned sync:{0x12u,0x34u,0x2Bu}){RadioProfile q;q.khz=khz;q.bw=bw;q.sf=sf;q.sync=sync;assert((q.txBlock()==nullptr)==q.txProfile());if(q.txBlock())assert(strlen(q.txBlock())<=23);}
 RadioProfile bench;assert(!strcmp(bench.txBlock(),"SET BANDWIDTH 500 kHz"));bench.bw=500;assert(!bench.txBlock());
 // Presets: the boot default stays receive-only; BENCH TX is exactly the approved configuration and the only one that may send.
 assert(PRESETS==3&&!strcmp(presetName(RadioProfile{}),"BENCH RX")&&!RadioProfile{}.txProfile());
 RadioProfile q;assert(q.parse(nextPreset(q))&&!strcmp(presetName(q),"BENCH TX"));
 assert(q.khz==915000&&q.bw==500&&q.sf==9&&q.cr==7&&q.sync==0x12&&q.preamble()==8&&q.txProfile());
 assert(q.parse(nextPreset(q))&&!strcmp(presetName(q),"US LONGFAST")&&q.meshLongFast()&&!q.txProfile());
 assert(q.parse(nextPreset(q))&&presetIndex(q)==0);                                       // and around again
 q.sf=8;assert(presetIndex(q)==-1&&!strcmp(presetName(q),"CUSTOM"));assert(q.parse(nextPreset(q))&&presetIndex(q)==0);
 puts("PASS radio page wrap, timing, TX reasons, presets and RX-only LongFast profile");}
