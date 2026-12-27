#pragma once
// The DICTIONARY card. Three tabs: the basics that work everywhere, every command, and your own shortcuts.
// ENTER explains the chosen one; ENTER again types it into the Terminal, ready to run.
namespace Console {
static void openCard(uint8_t card);static void unused();
namespace DictUi {
enum Tab:uint8_t{Basics,All,Yours,TABS};
static uint8_t tab=Basics;static unsigned sel=0;static bool detail=false,fromTerminal=false;static unsigned detailPage=0;
constexpr unsigned KNOWN=sizeof(NH::dictionary)/sizeof(NH::dictionary[0]);
constexpr bool basicsFit(){for(const auto& e:NH::basics){size_t a=0,b=0;while(e.key[a])++a;while(e.what[b])++b;if(a>7||b>15)return false;}return true;}
static_assert(basicsFit(),"a key over 7 or a meaning over 15 characters does not fit its column");
static unsigned yours(){unsigned n=0;for(const auto& e:userAliases.entries)if(*e.name)++n;return n;}
static const NH::UserAliases::Entry* mine(unsigned i){for(const auto& e:userAliases.entries)if(*e.name){if(!i)return &e;--i;}return nullptr;}
static unsigned count(uint8_t t){return t==Basics?NH::BASICS:t==All?KNOWN:yours();}
static void enter(){tab=Basics;sel=0;detail=false;detailPage=0;}
// The explanation text for the current pick, shared by the draw and the pager so they agree on length.
static const char* aboutOf(){if(!count(tab))return "";if(tab==Basics)return NH::basics[sel].detail;if(tab==All)return NH::dictionary[sel].detail;const auto* e=mine(sel);return e?e->target:"";}
static unsigned detailPages(){char lines[16][NH::Type::COLS+1];const unsigned tot=NH::Type::wrap(aboutOf(),lines,16);const unsigned per=NH::Type::ROWS-1;return tot?(tot+per-1)/per:1;}

static void draw(){
 constexpr unsigned rows=NH::Type::ROWS;const unsigned n=count(tab);if(sel>=n)sel=n?n-1:0;char b[24];
 if(detail&&n){
  const char *name,*about,*right;
  if(tab==Basics){const auto& e=NH::basics[sel];name=e.what;about=e.detail;right=e.key;}
  else if(tab==All){const auto& e=NH::dictionary[sel];name=e.name;about=e.detail;right=e.alias;}
  else{const auto* e=mine(sel);name=e->name;about=e->target;right="YOURS";}
  screen(PG_DICT+0x10+tab);header("DICTIONARY",right);text(0,name,SIGNAL);
  char lines[16][NH::Type::COLS+1];const unsigned tot=NH::Type::wrap(about,lines,16);const unsigned per=NH::Type::ROWS-1;
  const unsigned pc=tot?(tot+per-1)/per:1;if(detailPage>=pc)detailPage=pc-1;
  for(unsigned k=0;k<per;++k){const unsigned r=detailPage*per+k;if(r<tot)text(1+k,lines[r],IVORY);}
  pages(pc,detailPage);footer("ENTER","USE IT","ESC","BACK");done();return;
 }
 screen(PG_DICT+tab);const unsigned first=NH::Type::pageOf(sel);
 if(tab==Yours&&!n)snprintf(b,sizeof b,"YOURS");else snprintf(b,sizeof b,"%s %u/%u",tab==Basics?"BASICS":tab==All?"ALL":"YOURS",sel+1,n);
 header("DICTIONARY",b);
 for(unsigned i=0;i<rows&&first+i<n;++i){
  const unsigned at=first+i;const bool on=at==sel;
  if(tab==Basics)pair(i,NH::basics[at].key,NH::basics[at].what,on);
  else if(tab==Yours){const auto* e=mine(at);char what[NH::Type::COLS+1];NH::Type::fit(e->target,what,NH::Type::COLS-strlen(e->name)-1);if(on)bar(i,e->name,what);else paint(i,e->name,AMBER,what,IVORY);} // the name always shows
  else{const auto& e=NH::dictionary[at];const char* alias=strlen(e.name)+1+strlen(e.alias)<=NH::Type::COLS?e.alias:"";if(on)bar(i,e.name,alias);else paint(i,e.name,SIGNAL,alias,AMBER);}
 }
 if(!n){text(0,"NONE YET",AMBER);text(1,"N makes one. Type a");text(2,"name and a command:");text(3,"G=GPS START",SIGNAL);}
 pages((n+rows-1)/rows,first/rows);
 if(tab==Yours)footer("N","NEW","\1\2","TABS");else footer("ENTER","EXPLAIN","\1\2","TABS");
 done();
}
// Hands a line to the Terminal without running it.
static void type(const char* line){keyboard.load(line);compatMode=1;choosingMode=false;commandOverlay=true;dictionaryEdit=true;terminalValid=false;scrollback.offset=0;}
static void keys(const Keyboard_Class::KeysState& k,int dx,int dy,bool enterEdge,bool escape){
 const unsigned n=count(tab);char c=k.word.empty()?0:char(toupper((unsigned char)k.word.front()));
 if(escape){if(detail){detail=false;detailPage=0;}else if(fromTerminal){fromTerminal=false;deck.reset();openCard(0);}else deck.back(nav.selected);return;}
 if(dx){tab=uint8_t((int(tab)+TABS+dx)%TABS);sel=0;detail=false;detailPage=0;return;}
 if(dy&&detail){const unsigned pc=detailPages();
  if(pc<=1)toast("WHOLE PAGE");
  else if(dy>0){if(detailPage+1<pc)++detailPage;else toast("END OF ENTRY");}
  else{if(detailPage)--detailPage;else toast("START OF ENTRY");}
  return;}
 if(dy){if(n)sel=unsigned((int(sel)+int(n)*4+dy*(k.fn?int(NH::Type::ROWS):1))%int(n));else toast("NONE YET. N MAKES ONE");return;}
 if(enterEdge){
  if(!n){toast("NONE YET. N MAKES ONE");return;}
  if(!detail){detail=true;detailPage=0;return;}
  char line[72];if(tab==Basics)snprintf(line,sizeof line,"%s",NH::basics[sel].use);else if(tab==All)snprintf(line,sizeof line,"%s%s",NH::dictionary[sel].name,NH::takesArgs(NH::dictionary[sel].name)?" ":"");else snprintf(line,sizeof line,"%s",mine(sel)->name);
  if(!*line)scrollback.append("New shortcut: type\nG=GPS START");
  detail=false;type(line);return;
 }
 if(c=='N'||c=='+'){scrollback.append("New shortcut: type\nG=GPS START");type("");return;}
 if((c=='E'||k.del)&&tab==Yours&&n){char line[88];const auto* e=mine(sel);if(k.del)snprintf(line,sizeof line,"UNALIAS %s",e->name);else snprintf(line,sizeof line,"%s=%s",e->name,e->target);scrollback.append(k.del?"ENTER removes it":"Change it, then ENTER");type(line);return;}
 if(c=='E'||k.del){toast(tab==Yours?"NONE YET. N MAKES ONE":"BUILT IN: ONLY YOURS CHANGE");return;}
 unused();
}
}
}
