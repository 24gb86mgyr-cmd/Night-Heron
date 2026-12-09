#include "../src/RadioPolicy.h"
#include <cassert>
#include <cstdio>
int main(){using namespace NH;assert(radioPageMove(RadioPage::Receive,-1)==RadioPage::Test);assert(radioPageMove(RadioPage::Test,1)==RadioPage::Receive);assert(radioPageMove(RadioPage::Receive,1)==RadioPage::Position);assert(remainingSeconds(100,100,RADIO_RX_MS)==120);assert(remainingSeconds(119101,100,RADIO_RX_MS)==1);assert(remainingSeconds(120100,100,RADIO_RX_MS)==0);assert(remainingSeconds(5,UINT32_MAX-4,1000)==1);RadioProfile p;assert(p.preamble()==8);assert(p.parse("906875 250 11 5 2B")&&p.meshLongFast()&&p.preamble()==16&&!p.txProfile());assert(p.parse("915000 500 9 7 2B")&&!p.txProfile());puts("PASS radio page wrap, timing and RX-only LongFast profile");}
