#pragma once
// Stands between Bluetooth and MeshCore's engine. The engine trusts the phone: it would retune the radio,
// export the private key, or answer "sent" for a packet our radio never sends. So the phone may only
// use the commands listed here, and every other one gets an error it can show. New commands of a later
// app are refused until someone reads what they do.
#include <helpers/BaseSerialInterface.h>
#include <string.h>
namespace Pager {
enum class Verdict:uint8_t{Allow,Send,Radio,Protected};
// Command numbers: MeshCore companion-v1.19.0, examples/companion_radio/MyMesh.cpp.
inline Verdict judge(const uint8_t* f,size_t n){
 if(!n)return Verdict::Protected;
 switch(f[0]){
  case 1:case 22:                                   // app start, device query
  case 4:case 30:case 42:case 28:                   // read contacts, paths, connections
  case 10:case 31:case 40:case 43:case 56:case 59:case 60:case 64:case 20:case 5: // read messages, channels, settings, statistics, clock
  case 6:                                           // set the clock (the engine only moves it forward)
  case 8:case 13:case 15:case 17:case 18:case 29:case 32:case 58: // names, contacts and channels kept on this device
   return Verdict::Allow;
  case 9:return n>34&&(f[34]&0x10)?Verdict::Protected:Verdict::Allow; // a contact, but not one that may run commands here by radio
  case 39:return n==4?Verdict::Allow:Verdict::Send; // four bytes ask this device about itself, longer ones ask a remote
  case 2:case 3:case 7:case 16:case 25:case 26:case 27:case 36:case 50:case 52:case 55:case 57:case 62:case 65:return Verdict::Send;
  case 11:case 12:case 21:case 38:case 54:case 61:case 63:return Verdict::Radio; // tuning, power, what gets sent automatically
  default:return Verdict::Protected;                // keys, signing, PIN, position, reset, command line, unknown
 }
}
class PhoneGate:public BaseSerialInterface{
 BaseSerialInterface* link=nullptr;
 uint8_t error[2]{};bool answer=false,again=false;
 uint32_t seen[32]{};unsigned at=0;
 // One received message, whatever copy of it: sender, kind, time and text; not signal or path.
 static bool key(const uint8_t* f,size_t n,uint32_t& h){
  size_t i;if(n>14&&f[0]==16)i=4;else if(n>13&&f[0]==7)i=1;else return false; // direct message, protocol 3+ or older
  h=2166136261u;auto mix=[&](size_t a,size_t b){for(;a<b;++a)h=(h^f[a])*16777619u;};mix(i,i+6);mix(i+7,n);if(!h)h=1;return true;
 }
public:
 uint32_t refused=0,repeats=0;Verdict last=Verdict::Allow;bool clockSet=false,news=false;uint32_t time=0; // news: something for the screen
 void attach(BaseSerialInterface* l){link=l;}
 void enable()override{if(link)link->enable();}
 void disable()override{answer=again=false;if(link)link->disable();}
 bool isEnabled()const override{return link&&link->isEnabled();}
 bool isConnected()const override{return link&&link->isConnected();}
 void loop()override{if(link)link->loop();}
 bool isWriteBusy()const override{return link&&link->isWriteBusy();}
 size_t writeFrame(const uint8_t f[],size_t n)override{
  if(!link)return 0;uint32_t h;
  // The sender repeats a direct message until it hears an acknowledgement, and we never send one. The
  // engine queues every copy; the phone gets the first and, in its place, whatever comes next.
  if(key(f,n,h)){for(uint32_t s:seen)if(s==h){++repeats;again=true;return n;}const size_t w=link->writeFrame(f,n);if(w){seen[at]=h;at=(at+1)%32;}return w;}
  return link->writeFrame(f,n);
 }
 size_t checkRecvFrame(uint8_t f[])override{
  if(!link)return 0;
  if(answer){if(!link->writeFrame(error,2))return 0;answer=false;}   // nothing else until the phone has its answer
  if(again){again=false;f[0]=10;return 1;}                            // CMD_SYNC_NEXT_MESSAGE, for the copy we held back
  const size_t n=link->checkRecvFrame(f);if(!n)return 0;
  const Verdict v=judge(f,n);if(v==Verdict::Allow){if(f[0]==6&&n>=5){memcpy(&time,f+1,4);clockSet=true;}return n;}
  ++refused;last=v;news=true;error[0]=1;error[1]=v==Verdict::Protected?1:4;answer=true; // RESP_CODE_ERR: unsupported, or bad state
  if(link->writeFrame(error,2))answer=false;return 0;
 }
};
}
