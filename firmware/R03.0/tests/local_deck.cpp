#include "../src/LocalDeck.h"
#include "../src/CommandDictionary.h"
#include <cassert>
#include <cstdio>
using namespace NH;
int main(){
 char cmd[64]="c5 --peer";
 assert(expand(cmd,sizeof cmd)&&!strcmp(cmd,"C5 PEER"));
 strcpy(cmd,"mode --status");assert(expand(cmd,sizeof cmd)&&!strcmp(cmd,"MODE STATUS"));
 strcpy(cmd,"c5 --help");assert(expand(cmd,sizeof cmd)&&!strcmp(cmd,"DICT C5"));
 strcpy(cmd,"man c5");assert(expand(cmd,sizeof cmd)&&!strcmp(cmd,"DICT C5"));
 strcpy(cmd,"dict --browse");assert(expand(cmd,sizeof cmd)&&!strcmp(cmd,"DICT"));
 strcpy(cmd,"d --browse");assert(expand(cmd,sizeof cmd)&&!strcmp(cmd,"DICT"));
 strcpy(cmd,"faults --status");assert(expand(cmd,sizeof cmd)&&!strcmp(cmd,"FAULTS --STATUS"));
 strcpy(cmd,"flt --status");assert(expand(cmd,sizeof cmd)&&!strcmp(cmd,"FAULTS --STATUS"));
 strcpy(cmd,"flt --flash");assert(expand(cmd,sizeof cmd)&&!strcmp(cmd,"FAULTS --FLASH"));
 strcpy(cmd,"flt --help");assert(expand(cmd,sizeof cmd)&&!strcmp(cmd,"DICT FAULTS"));
 strcpy(cmd,"4cast --zip 02129");assert(expand(cmd,sizeof cmd)&&!strcmp(cmd,"4CAST --ZIP 02129"));
 LocalDeck d;uint8_t id=0;
 const uint8_t expected[]={0,2,3,4,8,10,14,16,17,18};
 static_assert(DECK_CARDS==sizeof expected);
 for(unsigned i=0;i<DECK_CARDS;++i){
  d.select(i,id);
  assert(d.index(id)==i&&id<MODE_COUNT);
  assert((d.extra?localId(d.extra):id)==expected[i]);
  if(d.extra){
   assert(extraNames[d.extra-1]);
   d.enter();d.move(1,id);assert(d.index(id)==i);d.back();
  }
 }
 d.move(1,id);assert(!d.extra&&id==0);
 d.move(-1,id);assert(d.extra==WKYBD_EXTRA);
 d.shortcut(localId(GNSS_EXTRA),id);assert(d.extra==GNSS_EXTRA);
 d.shortcut(uint8_t(Mode::Settings),id);
 SettingsMenu menu;
 const Mode modes[]={Mode::Settings,Mode::Power,Mode::Diagnostics,Mode::Diagnostics,Mode::Web};
 for(unsigned i=0;i<menu.count;++i){
  assert(menu.row==i&&menu.enter()==modes[i]&&menu.logs()==(i==3));
  id=uint8_t(modes[i]);
  assert(d.index(id)==5);
  assert(menu.back(id)&&id==uint8_t(Mode::Settings)&&!menu.editing);
  assert(!menu.back(id));menu.move(1);
 }
 assert(menu.row==0);menu.move(-1);assert(menu.row==4);
 assert(d.index(uint8_t(Mode::Dictionary))==0);
 puts("PASS carousel IDs, wrap, Settings children and Back");
}
