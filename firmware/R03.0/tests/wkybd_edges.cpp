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
 // A2 navigation layer: one key edge, one action, never text.
 auto navPrev=decide(1,';',false,false,false,true,false,false);
 assert(navPrev.result==Result::Nav&&navPrev.nav==NHLink::NavAction::FocusPrev);
 auto navNext=decide(1,'.',false,false,false,true,false,false);
 assert(navNext.result==Result::Nav&&navNext.nav==NHLink::NavAction::FocusNext);
 auto home=decide(1,'h',false,false,false,true,false,false);
 assert(home.result==Result::Nav&&home.nav==NHLink::NavAction::Home);
 auto term=decide(1,'t',false,false,false,true,false,false);
 assert(term.result==Result::Nav&&term.nav==NHLink::NavAction::Terminal);
 auto open=decide(0,0,true,true,false,true,false,false);
 assert(open.result==Result::Nav&&open.nav==NHLink::NavAction::Open);
 assert(decide(1,'m',false,false,false,true,false,false).result==Result::Mirror);
 // Plain keys keep their original text meaning, including an IPv4 dot.
 assert(decide(1,'.',false,false,false,false,false,false).kind==Kind::Text);
 assert(decide(1,'.',false,false,false,false,false,false).text==uint8_t('.'));
 assert(decide(1,';',false,false,false,false,false,false).text==uint8_t(';'));
 // FN letters outside the closed set fail closed instead of typing.
 assert(decide(1,'z',false,false,false,true,false,false).result==Result::Reject);
 assert(decide(1,'h',true,false,false,true,false,false).result==Result::Reject);
 // Navigation never fires twice from a held or repeated edge.
 assert(decide(0,0,true,false,false,true,false,false).result==Result::Reject);
 NH::LocalDeck d; uint8_t legacy=0;for(unsigned i=0;i<NH::DECK_CARDS-1;++i){assert(d.index(legacy)==i);d.move(1,legacy);}
 assert(d.index(legacy)==NH::DECK_CARDS-1&&d.extra==NH::WKYBD_EXTRA);d.enter();assert(d.open);d.back();d.move(1,legacy);assert(d.index(legacy)==0);
}
