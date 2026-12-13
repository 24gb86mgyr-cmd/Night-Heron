#include "../src/ZbPeer.h"
#include <cassert>
#include <cstdio>
#include <cstring>
using namespace NH;
int main(){ZbPeer p;const char* ready="ZB_STATE=READY\nZB_ROLE=COORDINATOR\nZB_CHANNEL=15\nZB_NOTE=initialized, no join attempted\nZB_JOINED=NO\nZB_EXPERIMENTAL=1\n";assert(p.observe(ready,1000,true)&&p.fresh(1000)&&p.state(1000)==ZbPeer::State::Ready&&p.channel==15&&!strcmp(p.role,"COORDINATOR")&&!strcmp(p.note,"initialized, no join attempted"));
ZbPeer p2;assert(p2.observe("ZB_STATE=NOT_INITIALIZED\nZB_ROLE=NONE\nZB_CHANNEL=0\nZB_NOTE=n/a\nZB_JOINED=NO\n",2000,true)&&p2.state(2000)!=ZbPeer::State::Ready);
ZbPeer p3;assert(p3.observe("ZB_STATE=FAULT\nZB_ROLE=NONE\nZB_CHANNEL=0\nZB_NOTE=platform_config failed: -1\n",1500,true)&&p3.state(1500)==ZbPeer::State::Fault&&!strcmp(p3.note,"platform_config failed: -1"));
ZbPeer p4;assert(!p4.observe("NOT A ZB RESPONSE\n",3000,true)&&p4.state(3000)==ZbPeer::State::NotObserved);
ZbPeer p5;assert(p5.observe(ready,0,true)&&p5.state(300001)==ZbPeer::State::Stale);
ZbPeer p6;assert(!p6.observe(ready,1000,false));
ZbPeer p7;assert(!p7.observe("ZB_STATE=\xff\xfe\n",4000,true));
ZbPeer p8;assert(!p8.observe(nullptr,5000,true));
puts("ZbPeer observe/state/fresh, fault, stale, incomplete-frame and malformed-input tests passed");}
