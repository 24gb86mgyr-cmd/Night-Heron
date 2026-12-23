#pragma once
#include <stdint.h>
namespace NH {
// MeshCore packets carry the private LoRa sync word. The receiver drops everything else before the
// firmware sees it, so with Meshtastic's 0x2B here no MeshCore node could ever be heard.
constexpr uint8_t MESHCORE_SYNC=0x12;
struct MeshSessionPolicy {
 bool lab=false,running=false,armed=false,pager=false;
 uint32_t started=0,armedAt=0,airMs=0;
 unsigned frames=0;
 void begin(bool l,uint32_t now,bool continuous=false){pager=continuous&&!l;lab=l;running=true;armed=false;started=now;armedAt=airMs=frames=0;}
 bool live(uint32_t now)const{return running&&((pager&&!lab)||uint32_t(now-started)<120000);}
 bool arm(uint32_t now,bool physical,bool clock){if(!live(now)||!lab||!physical||!clock||armed)return false;armed=true;armedAt=now;return true;}
 bool allowed(uint32_t now)const{return live(now)&&lab&&armed&&uint32_t(now-armedAt)<90000&&frames<12&&airMs<3000;}
 bool reserve(uint32_t now,uint32_t a){if(!allowed(now)||!a||a>3000-airMs)return false;airMs+=a;++frames;return true;}
 void stop(){running=armed=pager=false;}
};
}
