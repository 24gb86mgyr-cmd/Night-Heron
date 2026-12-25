#include "../LinkInput.h"
#include <cassert>
int main(){
 using namespace NHLink;
 uint8_t b[WireSize]{};
 Event e{Kind::Text,1,'A'}, out{};
 assert(encode(e,b,sizeof b));
 assert(decode(b,sizeof b,out));
 assert(out.kind==Kind::Text && out.sequence==1 && out.text=='A');
 SequenceGate gate;
 assert(gate.accept(out)); assert(!gate.accept(out));
 assert(!gate.accept(Event{Kind::Enter,0,0}));
 assert(gate.accept(Event{Kind::Enter,2,0}));
 assert(!gate.accept(Event{Kind::Text,3,10}));
 assert(!decode(b,sizeof b-1,out));
 b[0]=2; assert(!decode(b,sizeof b,out)); b[0]=1;
 b[1]=255; assert(!decode(b,sizeof b,out));
 assert(!encode(Event{Kind::Home,3,'x'},b,sizeof b));
 assert(encode(Event{Kind::Home,3,0},b,sizeof b));
 assert(decode(b,sizeof b,out)); assert(gate.accept(out));
}
