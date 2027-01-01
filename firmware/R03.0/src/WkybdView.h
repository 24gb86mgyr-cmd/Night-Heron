// Included within Console. Existing display primitives and palette are reused.
#pragma once
// Portable dependencies are included at global scope by main.cpp.
namespace Wkybd {
using NHAdvPort::Phase;
static char host[16]{};
static uint8_t length=0;
static bool owns=false,armed=false,fault=false;
static unsigned previousActions=0,priorActions=0;
static NHAdvPort::Status shown{};
static const char* notice="";
static bool mirrorOn=false;
static uint32_t mirrorSeen=0;
static ::NHWkybd::Recovery retry;
static bool visible(){return displayOK&&deck.open&&deck.extra==NH::WKYBD_EXTRA&&!commandOverlay&&nav.state(millis())==NH::Screen::Status;}
static bool eligible(){
 return visible()&&Net::station&&WiFi.status()==WL_CONNECTED&&!Net::input&&!Net::joining&&!Net::pending&&
        !fieldBusy()&&!Survey::running&&!Web::active()&&PowerStats::monitor.allow();
}
// Mirror consent belongs to one session only. Every boundary drops it, so a
// reconnected link never inherits the previous session's authorization.
static void mirrorRelease(){
 mirrorOn=false;mirrorSeen=0;dirty=true;
 NHAdvPort::mirrorConsent(false);
}
static void suspend(){
 if(!owns)return;
 NHAdvPort::cancel();owns=armed=false;fault=true;retry.cancel();mirrorRelease();
 notice="LINK STOPPED / ENTER TO RETRY";dirty=true;
}
static void open(){
 owns=armed=fault=false;length=0;host[0]=0;notice="";shown=NHAdvPort::status();retry.reset();mirrorRelease();dirty=true;
 // A previously paired P4 is offered without retyping. Authentication and the
 // P4 physical consent are unchanged; only manual address entry is removed.
 char saved[16];
 if(NHAdvPort::remembered(saved,sizeof saved)){
  const size_t n=strlen(saved);
  if(n<sizeof host){memcpy(host,saved,n+1);length=uint8_t(n);}
 }
}
// Reconnect only while this surface is visible and eligible. Every attempt is
// a fresh authenticated session; no keystroke or command is ever replayed, and
// all of them share one recovery epoch so the budget cannot be restarted.
static void tick(){
 if(owns&&!eligible())suspend();
 if(!visible())return;
 const auto s=NHAdvPort::status();
 if(s.phase!=shown.phase||s.comparison!=shown.comparison){
  if(s.phase==Phase::Active)armed=false;
  if(owns&&(s.phase==Phase::Fault||s.phase==Phase::Idle)){
   owns=armed=false;fault=true;
   notice=length?"LINK LOST / RETRYING":"LINK LOST / ENTER TO RETRY";
   retry.fault(millis());mirrorRelease();
  }
  shown=s;dirty=true;
 }
 if(mirrorOn){
  const uint32_t revision=NHAdvPort::mirrorRevision();
  if(revision!=mirrorSeen){mirrorSeen=revision;dirty=true;}
 }
 if(!owns&&fault&&length){
  switch(retry.tick(millis(),eligible())){
   case ::NHWkybd::Recovery::Action::None: break;
   case ::NHWkybd::Recovery::Action::Expired:
    notice="RECOVERY EXPIRED / ENTER TO RETRY";dirty=true;break;
   case ::NHWkybd::Recovery::Action::Retry:
    if(NHAdvPort::start(host)){
     fault=false;notice="";owns=true;armed=false;shown=NHAdvPort::status();
     retry.started(true,millis());
    } else retry.started(false,millis());
    dirty=true;break;
  }
 }
}
static void observe(uint64_t current,unsigned actions=0){
 priorActions=previousActions;previousActions=actions;
 if(owns&&!armed&&shown.phase==Phase::Active&&!current){armed=true;retry.authorized();dirty=true;}
}
static void key(const Keyboard_Class::KeysState& keys,bool enter,bool escape,uint64_t prior,uint64_t current){
 if(escape){NHAdvPort::cancel();owns=armed=fault=false;host[0]=0;length=0;retry.reset();mirrorRelease();deck.back();dirty=true;return;}
 if(owns&&!eligible()){suspend();return;}
 const auto phase=NHAdvPort::status().phase;
 if(owns){
  if(phase==Phase::Compare){if(enter&&keys.word.empty()&&!keys.del&&!keys.ctrl)NHAdvPort::approve();return;}
  if(phase!=Phase::Active||!armed)return;
  auto event=::NHWkybd::decide(unsigned(keys.word.size()),keys.word.empty()?0:keys.word[0],
       keys.enter,enter,keys.del,keys.fn,keys.ctrl,priorActions&&(prior&current));
  if(event.result==::NHWkybd::Result::Reject){suspend();notice="KEY OVERLAP / LINK STOPPED";return;}
  if(event.result==::NHWkybd::Result::Nav){
   if(!NHAdvPort::nav(event.nav))suspend();
   else if(event.nav==NHLink::NavAction::Home||event.nav==NHLink::NavAction::Terminal||event.nav==NHLink::NavAction::Open){
    // View-changing navigation releases the P4 editor but keeps the
    // authenticated control session, so the transport stays up and there is
    // nothing to recover unless the P4 reports a fault.
    dirty=true;
   }
   return;
  }
  if(event.result==::NHWkybd::Result::Mirror){
   mirrorOn=!mirrorOn;
   NHAdvPort::mirrorConsent(mirrorOn);
   if(!NHAdvPort::nav(mirrorOn?NHLink::NavAction::MirrorOn:NHLink::NavAction::MirrorOff))suspend();
   else notice=mirrorOn?"MIRROR ON":"MIRROR OFF";
   dirty=true;return;
  }
  if(event.result==::NHWkybd::Result::Send&&!NHAdvPort::key(event.kind,event.text))suspend();
  return;
 }
 if(phase!=Phase::Idle&&phase!=Phase::Fault)return;
 if(enter){
  if(!NHAdvPort::configured()){notice="PAIR KEY NOT PROVISIONED";return;}
  if(!eligible()){notice="CONNECT WI-FI / STOP ACTIVE JOB";return;}
  if(!length){notice="NO P4 SAVED / ENTER IPv4";return;}
  if(!NHAdvPort::start(host)){notice="CHECK IPv4 / TRY AGAIN";return;}
  fault=false;notice="";owns=true;armed=false;retry.reset();mirrorRelease();shown=NHAdvPort::status();return;
 }
 if(keys.del&&length){host[--length]=0;return;}
 if(keys.word.size()==1&&!keys.ctrl&&!keys.fn){
  const char c=keys.word[0];if((c>='0'&&c<='9')||c=='.'){
    if(length<sizeof(host)-1){host[length++]=c;host[length]=0;notice="";}
    else notice="IPv4 ADDRESS FULL";
  }
 }
}
static void draw(){
 char b[40];
 line(8,24,"P4 / AUTHENTICATED WI-FI",SIGNAL);
 snprintf(b,sizeof b,"P4 IPv4: %s",length?host:"_");line(8,40,b,IVORY);
 if(owns){
  switch(shown.phase){
   case Phase::Connecting:line(8,58,"TLS CONNECTING",AMBER);break;
   case Phase::Offer:line(8,58,"WAITING FOR P4 OFFER",AMBER);break;
   case Phase::Compare:
    snprintf(b,sizeof b,"PAIR %06lu",(unsigned long)shown.comparison);line(8,58,b,NEON,2);
    line(8,80,"COMPARE WITH P4 / ENTER IF SAME",IVORY);line(8,93,"THEN APPROVE ON P4",MUTED);break;
   case Phase::ReadyWait:line(8,58,"APPROVE PAIRING ON P4",AMBER);break;
   case Phase::Active:
    line(8,58,armed?mirrorOn?"REMOTE + MIRROR":"REMOTE KEYBOARD ACTIVE":"RELEASE KEYS TO ARM",SIGNAL);
    if(mirrorOn){
     char row[NHLink::MirrorText+1];bool any=false;
     for(unsigned i=0;i<NHLink::MirrorRows;++i){
      if(!NHAdvPort::mirrorRow(i,row,sizeof row))row[0]=0;
      if(row[0]){line(8,68+8*int(i),row,MUTED);any=true;}
     }
     if(!any)line(8,68,"MIRROR ARMED / NO OUTPUT YET",MUTED);
    }else{
     line(8,76,"TYPE ON ADV / READ P4 DISPLAY",IVORY);
     line(8,89,"FN ; . FOCUS / FN ENTER OPEN",MUTED);
    }
    break;
   default:line(8,58,"LINK CLOSING / WAIT",AMBER);break;
  }
 }else{
  line(8,58,notice[0]?notice:length?"ENTER TO CONNECT SAVED P4":NHAdvPort::configured()?"ENTER P4 IPv4, THEN ENTER":"PAIR KEY NOT PROVISIONED",fault?RED:AMBER);
  line(8,78,length?"DIGITS REPLACE / ESC EXIT":"LOCAL PAIRING REQUIRED",MUTED);
 }
 footer("ESC DISCONNECT / BACK",owns?"FN NAV / M MIRROR":"NO BACKEND REQUIRED");
}
}
