#pragma once
// PHOSPHOR's display rules, applied to every pager screen (the same checks as R03.0/tests/screens).
#include <set>
static std::string pictures;static unsigned drawn=0;
static double light(uint16_t c){auto f=[](double v){return v<=0.03928?v/12.92:pow((v+0.055)/1.055,2.4);};return 0.2126*f((c>>11)/31.0)+0.7152*f((c>>5&63)/63.0)+0.0722*f((c&31)/31.0);}
static void look(const std::string& name,bool longNames=false){
 where="screen "+name;++drawn;
 if(!pictures.empty()){FILE* o=fopen((pictures+"/"+name+".ppm").c_str(),"wb");if(o){fprintf(o,"P6\n240 135\n255\n");for(auto& row:panel.px)for(uint16_t c:row){fputc((c>>11)*255/31,o);fputc((c>>5&63)*255/63,o);fputc((c&31)*255/31,o);}fclose(o);}}
 std::vector<const Run*> v;for(const auto& r:panel.runs)if(r.left>0&&r.s.find_first_not_of(' ')!=std::string::npos)v.push_back(&r);
 CHECK(!v.empty(),"nothing is written on this screen");
 for(size_t i=0;i<v.size();++i){
  const Run& a=*v[i];const char* s=a.s.c_str();const double x=light(a.fg),y=light(a.bg),contrast=(std::max(x,y)+0.05)/(std::min(x,y)+0.05);
  CHECK(a.cap>=15,"[%s] capitals are %d px",s,a.cap);CHECK(contrast>=4.5,"[%s] contrast is only %.1f:1",s,contrast);CHECK(!a.clipped,"[%s] loses the tail of a letter",s);
  CHECK(a.s.back()!='~'||longNames,"[%s] is cut",s);CHECK(a.left==a.w*a.cap,"[%s] is partly covered or off the panel",s);
  for(size_t j=i+1;j<v.size();++j){const Run& b=*v[j];const int at=a.y+a.capTop,bt=b.y+b.capTop;CHECK(a.x>=b.x+b.w||b.x>=a.x+a.w||at>=bt+b.cap+4||bt>=at+a.cap+4,"[%s] and [%s] are less than 4 px apart",s,b.s.c_str());}
 }
}
struct Shot{const char* name;std::function<void()> set;bool longNames=false;};
static void openRow(const char* name){inbox();gather();for(unsigned i=0;i<talkCount;++i)if(!strcmp(talks[i].name,name))memcpy(chosen,talks[i].conv,CONV);dirty=true;run(2);tap(ENTER);run(2);}
static void more(unsigned row){inbox();moreRow=row;go(Page::More);run(2);tap(ENTER);run(2);}
static void empty(){Draft* d=messages.draft(open_);if(d)d->text[0]=0;dirty=true;run(1);}
static std::vector<Shot> shots(Node& ada,Node& bay,Node& mia){
 inbox();hear(ada.mesh.advert());hear(bay.mesh.advert(ADV_TYPE_REPEATER));hear(mia.mesh.advert());
 {static Node far("Quay, (relay) jumping gypsy 31c",91);far.mesh.know(the_mesh.self_id);hear(far.mesh.advert());hear(far.mesh.direct("q,g;y! Tails and commas, (brackets) and Wide Words MMMM.",1798020001u));}
 hear(mia.mesh.direct("Meet at pier 7 at nine. Bring the long rope, two lamps and the spare battery for the relay, and tell Ada that the tide gate opens at eight.",1798020002u));hear(ada.mesh.channel("Caf\xC3\xA9 is open \xE2\x80\x94 it\xE2\x80\x99s warm\xE2\x80\xA6 \xF0\x9F\x9A\xA2",1798020003u));
 return {
  {"inbox",[]{inbox();},true},{"inbox-last",[]{inbox();tap(UP);},true},{"inbox-paused",[]{inbox();radio_driver.pause(true);dirty=true;run(2);},true},
  {"talk",[]{openRow("Mia Lopez");}},{"talk-older",[]{openRow("Mia Lopez");tap(UP);tap(UP);}},{"talk-channel",[]{openRow("# Public");}},{"talk-long-name",[]{openRow("Quay, (relay) jumping g");},true},
  {"talk-writing",[]{openRow("Mia Lopez");type("On my way");}},{"talk-writing-23",[]{openRow("Mia Lopez");type("abcdefghijklmnopqrstuvw");}},{"talk-writing-160",[]{openRow("Mia Lopez");for(int i=0;i<160;++i)tap({4,3});}},
  {"talk-empty",[]{inbox();uint8_t c[CONV]={'D',9,9,9};openTalk(c,"New Contact");run(2);}},
  {"review",[]{openRow("Mia Lopez");type("On my way to the pier now, ETA ten minutes, bring a rope");tap(ENTER);}},{"review-long",[]{openRow("Mia Lopez");type("On my way to the pier now, ETA ten minutes, bring a rope. The lamp is in the blue box and the spare battery is next to it.");tap(ENTER);}},
  {"more",[]{inbox();tap(TAB);}},{"more-last",[]{inbox();tap(TAB);tap(UP);}},{"contacts",[]{more(MContacts);},true},{"repeaters",[]{more(MRepeaters);}},{"repeater",[]{more(MRepeaters);tap(ENTER);}},
  {"radio",[]{more(MRadio);}},{"radio-paused",[]{more(MRadio);tap(ENTER);}},{"radio-lab",[]{more(MRadio);tap(RIGHTK);}},
  {"phone-off",[]{more(MPhone);}},{"phone-waiting",[]{more(MPhone);tap(ENTER);}},{"phone-connected",[]{more(MPhone);tap(ENTER);simPhone.near=true;run(3);say("\x07");toastEnd();run(2);}},
  {"settings",[]{more(MSettings);}},{"settings-last",[]{more(MSettings);tap(UP);}},{"exit-one",[]{simAppCount=1;more(MExit);}},{"exit-two",[]{simAppCount=2;more(MExit);}},
  {"help-inbox",[]{inbox();type("h");}},{"help-radio",[]{more(MRadio);type("h");}},{"help-phone",[]{more(MPhone);type("h");}},{"help-all",[]{more(MHelp);}},
 };
}
static void calm(){if(page==Page::Review)go(Page::Talk);empty();explaining=false;radio_driver.pause(false);radio_driver.select(0);if(bluetoothUp&&gate.isEnabled()){gate.disable();settings.phone=0;}simPhone.near=false;simAppCount=1;settings.bright=5;settings.idle=300;settings.beep=1;toastOn=false;listRow=settingsRow=moreRow=0;simBoot=nullptr;inbox();run(80);}
static std::vector<Shot> all;
static void everyScreen(Node& ada,Node& bay,Node& mia){
 settings.idle=300;all=shots(ada,bay,mia);
 for(const auto& s:all){calm();s.set();toastEnd();run(2);for(unsigned i=0;i<12;++i){cardSel=uint8_t(i);dirty=true;run(1);look(std::string(s.name)+(cardCount>1?std::string("-")+char('a'+i):""),s.longNames);if(i+1u>=cardCount)break;}
  cardSel=0;dirty=true;run(1);const auto before=picture();toast("NOTHING IS LOST WHEN A MESSAGE COVERS THE FOOTER");run(1);look(std::string(s.name)+"-message",s.longNames);toastEnd();run(1);CHECK(before==picture()||page==Page::Radio||page==Page::Phone,"a message left marks behind");}
 {calm();air.beginCode=-2;radio_driver.fault=nullptr;radio_driver.power();more(MRadio);look("radio-missing");inbox();look("inbox-no-radio",true);air.beginCode=0;radio_driver.power();radio_driver.begin();}
 printf("  %u pictures checked\n",drawn);
}
static const char* const letters="abcdefghijklmnopqrstuvwxyz0123456789 -=[]\\'";
static std::vector<K> keys(){std::vector<K> v={ENTER,DEL,ESC,TAB,UP,DOWN,LEFTK,RIGHTK,FNUP,FNDOWN};for(const char* c=letters;*c;++c)v.push_back(at(*c));v.push_back(at('H'));v.push_back(at('?'));return v;}
static void everyKey(Node&,Node&,Node&){
 unsigned n=0;for(const auto& s:all)for(const K& k:keys()){calm();s.set();toastEnd();run(2);where=std::string("key ")+std::to_string(k.x)+","+std::to_string(k.y)+" on "+s.name;const auto before=picture();const unsigned boots=ESP.restarts;hold({k});run(1);CHECK(picture()!=before||ESP.restarts!=boots,"no visible answer");release();++n;}
 printf("  %u key presses on %u screens\n",n,unsigned(all.size()));
}
static void monkey(Node& ada,Node& mia){
 calm();const auto k=keys();uint32_t seed=20261222;auto next=[&](uint32_t n){seed=seed*1664525u+1013904223u;return (seed>>8)%n;};where="random use";unsigned sent=0;
 for(int i=0;i<20000;++i){
  K q=k[next(uint32_t(k.size()))];if(!next(12))q.fn=true;if(!next(4))q=ENTER;tap(q);
  if(!next(250)&&air.listening){char t[60];snprintf(t,sizeof t,"Random %u",next(100000));hear(next(2)?ada.mesh.channel(t,1799000000u+uint32_t(i)):mia.mesh.direct(t,1799000000u+uint32_t(i)));++sent;}
  if(!next(300))simPhone.near=!simPhone.near;if(!next(60)){std::string f;for(unsigned n=1+next(70);n--;)f+=char(next(256));simPhone.toDevice.push_back(f);simPhone.toPhone.clear();}
  if(!next(900))wait(settings.idle*1000u+2000);if(!next(3000))simAppCount=1+next(2);
  CHECK(!air.transmitted&&radio_driver.profile()<PROFILE_COUNT&&(air.mhz==910.525f||air.mhz==915.0f)&&air.power==2,"the radio stays on its two channels and silent");if(failures>20)break;
 }
 simAppCount=1;printf("  20000 random keys, %u packets, a phone sending noise\n",sent);
}
