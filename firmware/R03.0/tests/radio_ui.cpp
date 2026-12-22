#include "../src/RadioPolicy.h"
#include <cassert>
#include <initializer_list>
#include <cstdio>
int main(){using namespace NH;assert(radioPageMove(RadioPage::Receive,-1)==RadioPage::Test);assert(radioPageMove(RadioPage::Test,1)==RadioPage::Receive);assert(radioPageMove(RadioPage::Receive,1)==RadioPage::Position);assert(remainingSeconds(100,100,RADIO_RX_MS)==120);assert(remainingSeconds(119101,100,RADIO_RX_MS)==1);assert(remainingSeconds(120100,100,RADIO_RX_MS)==0);assert(remainingSeconds(5,UINT32_MAX-4,1000)==1);RadioProfile p;assert(p.preamble()==8);assert(p.parse("906875 250 11 5 2B")&&p.meshLongFast()&&p.preamble()==16&&!p.txProfile());assert(p.parse("915000 500 9 7 2B")&&!p.txProfile());
 // txBlock() must agree with txProfile() everywhere and fit one 38-column row.
 for(unsigned khz:{868000u,902000u,902500u,915000u,922500u,923000u})for(unsigned bw:{125u,250u,500u})for(unsigned sf=7;sf<=12;++sf)for(unsigned sync:{0x12u,0x34u,0x2Bu}){RadioProfile q;q.khz=khz;q.bw=bw;q.sf=sf;q.sync=sync;assert((q.txBlock()==nullptr)==q.txProfile());if(q.txBlock())assert(strlen(q.txBlock())<=38);}
 RadioProfile bench;assert(!strcmp(bench.txBlock(),"SET BANDWIDTH TO 500 kHz"));bench.bw=500;assert(!bench.txBlock());
 puts("PASS radio page wrap, timing and RX-only LongFast profile");}
