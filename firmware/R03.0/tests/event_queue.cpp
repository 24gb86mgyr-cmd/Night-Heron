#include "../src/EventQueue.h"
#include <cassert>
#include <cstdio>
using namespace NHWkybd;
using NHLink::Kind;
using NHLink::NavAction;
int main(){
 EventQueue q;
 // Interleaved navigation and text must drain in issue order, never grouped.
 assert(q.pushKey(Kind::Text,'A'));
 assert(q.pushNav(NavAction::FocusNext));
 assert(q.pushKey(Kind::Text,'B'));
 assert(q.pushNav(NavAction::Open));
 assert(q.pushKey(Kind::Enter,0));
 assert(q.size()==5);
 Event e{};
 assert(q.pop(e)&&!e.isNav&&e.kind==Kind::Text&&e.text=='A');
 assert(q.pop(e)&&e.isNav&&e.nav==NavAction::FocusNext);
 assert(q.pop(e)&&!e.isNav&&e.text=='B');
 assert(q.pop(e)&&e.isNav&&e.nav==NavAction::Open);
 assert(q.pop(e)&&!e.isNav&&e.kind==Kind::Enter);
 assert(!q.pop(e)&&q.size()==0);
 // Text followed by navigation keeps the text ahead: no reordering by kind.
 assert(q.pushKey(Kind::Text,'C'));
 assert(q.pushNav(NavAction::Home));
 assert(q.pop(e)&&!e.isNav&&e.text=='C');
 assert(q.pop(e)&&e.isNav&&e.nav==NavAction::Home);
 // Contrived headers are refused rather than queued.
 assert(!q.pushNav(static_cast<NavAction>(0))&&q.size()==0);
 assert(!q.pushKey(static_cast<Kind>(0),0)&&q.size()==0);
 // The queue is bounded and refuses overflow instead of dropping silently.
 for(unsigned i=0;i<EventQueue::Capacity;++i)assert(q.pushKey(Kind::Text,char('a'+i%26)));
 assert(q.full()&&!q.pushKey(Kind::Text,'z'));
 assert(!q.pushNav(NavAction::FocusPrev)&&q.size()==EventQueue::Capacity);
 // Every queued event survives a full drain in order after a refusal.
 unsigned seen=0;
 while(q.pop(e)){assert(!e.isNav);++seen;}
 assert(seen==EventQueue::Capacity);
 // Clearing a session boundary purges everything, including pending nav.
 assert(q.pushKey(Kind::Text,'A'));
 assert(q.pushNav(NavAction::Terminal));
 q.clear();
 assert(q.size()==0&&!q.pop(e));
 assert(q.pushNav(NavAction::MirrorOn)&&q.pop(e)&&e.nav==NavAction::MirrorOn);
 puts("PASS ordered event queue: shared sequence, refusal on overflow, purge on boundary");
}
