#include "../src/WkybdEdges.h"
#include "../src/LocalDeck.h"
#include <cassert>
#include <initializer_list>
using namespace NHWkybd;
int main(){
 using NHLink::Kind;
 assert(decide(0,0,false,false,false,false,false,false).result==Result::Ignore);
 for(char c: {'H','E','L','P'}){auto e=decide(1,c,false,false,false,false,false,false);assert(e.result==Result::Send&&e.text==uint8_t(c));}
 assert(decide(0,0,true,true,false,false,false,false).kind==Kind::Enter);
 assert(decide(0,0,true,false,false,false,false,true).result==Result::Reject);
 assert(decide(2,'H',false,false,false,false,false,false).result==Result::Reject);
 assert(decide(1,'H',false,false,false,false,false,true).result==Result::Reject);
 assert(decide(1,'H',false,false,false,false,true,false).result==Result::Reject);
 assert(decide(1,',',false,false,false,true,false,false).kind==Kind::Left);
 assert(decide(1,'/',false,false,false,true,false,false).kind==Kind::Right);
 assert(decide(0,0,false,false,true,false,false,false).kind==Kind::Backspace);
 NH::LocalDeck d; uint8_t legacy=0;for(unsigned i=0;i<19;++i){assert(d.index(legacy)==i);d.move(1,legacy);}
 assert(d.index(legacy)==19&&d.extra==NH::WKYBD_EXTRA);d.enter();assert(d.open);d.back();d.move(1,legacy);assert(d.index(legacy)==0);
}
