#pragma once
#include <stdint.h>
namespace NH {
// Versioned, fixed-layout NVS value. Never stores network credentials.
struct DeviceSettings {
 uint8_t version=1, active=80, idle=12, bootSeconds=15;
 uint16_t idleSeconds=60;
 uint8_t startup=0, reserved=0; // 0 launcher, 1 terminal, 2 WEXP
 bool valid() const {return version==1&&active>=10&&idle<=active&&bootSeconds<=30&&idleSeconds<=600&&startup<=2&&reserved==0;}
 static unsigned adjust(unsigned value,int delta,unsigned low,unsigned high){int v=int(value)+delta;return v<int(low)?low:v>int(high)?high:unsigned(v);}
 void change(unsigned row,int direction){
  if(direction!=1&&direction!=-1)return;
  switch(row){case 0:active=adjust(active,direction*5,10,255);if(idle>active)idle=active;break;
   case 1:idle=adjust(idle,direction*2,0,active);break;
   case 2:bootSeconds=adjust(bootSeconds,direction,0,30);break;
   case 3:idleSeconds=adjust(idleSeconds,direction*15,0,600);break;
   case 4:startup=uint8_t((int(startup)+direction+3)%3);break;default:break;}
 }
};
struct UserSettings {
 uint8_t version=2, brightness=2, bootSeconds=3, logMode=0;
 uint16_t idleSeconds=30; uint8_t autoConnect=1, highContrast=1; // highContrast: shown as "Neon glow"; the stored byte keeps its old name and default
 static constexpr unsigned ROWS=6;
 uint8_t active()const{return uint8_t((unsigned(brightness)*255+5)/10);}
 uint8_t idle()const{return uint8_t(active()/2);}
 bool valid()const{return version==2&&brightness>=1&&brightness<=10&&bootSeconds<=30&&idleSeconds<=600&&logMode<=1&&autoConnect<=1&&highContrast<=1;}
 void migrate(const DeviceSettings& v){brightness=DeviceSettings::adjust((unsigned(v.active)*10+127)/255,0,1,10);bootSeconds=v.bootSeconds;idleSeconds=v.idleSeconds;}
 void change(unsigned row,int d){if(d!=1&&d!=-1)return;switch(row){case 0:brightness=DeviceSettings::adjust(brightness,d,1,10);break;case 1:bootSeconds=DeviceSettings::adjust(bootSeconds,d,0,30);break;case 2:idleSeconds=DeviceSettings::adjust(idleSeconds,d*15,0,600);break;case 3:logMode^=1;break;case 4:autoConnect^=1;break;case 5:highContrast^=1;break;}}
};
static_assert(sizeof(UserSettings)==8,"Settings v2 NVS layout");
static_assert(sizeof(DeviceSettings)==8,"Settings NVS layout");
}
