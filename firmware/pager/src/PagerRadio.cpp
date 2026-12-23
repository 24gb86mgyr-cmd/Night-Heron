#include "PagerRadio.h"
#include <SPI.h>
#include <RadioLib.h>
#include <M5Cardputer.h>
#include <utility/PI4IOE5V6408_Class.hpp>
#include <math.h>
static_assert(NH::MESHCORE_SYNC==RADIOLIB_SX126X_SYNC_WORD_PRIVATE,"MeshCore uses the private sync word");
namespace {
// The cap exactly as PHOSPHOR drives it (R03.0/src/BenchRadio.h), which HERON has seen receive.
SPIClass bus(HSPI);
Module module(5,4,3,6,bus,SPISettings(2000000,MSBFIRST,SPI_MODE0));
SX1262 chip(&module);
m5::PI4IOE5V6408_Class ioe(0x43,100000,&m5::In_I2C);
volatile bool irq=false;bool expander=false;
void IRAM_ATTR onPacket(){irq=true;}
}
namespace Pager {
bool Radio::power(){
 fault=nullptr;ready=false;
 expander=m5::In_I2C.getSDA()==8&&m5::In_I2C.getSCL()==9&&m5::In_I2C.scanID(0x43,100000);
 if(expander&&(!ioe.begin()||!ioe.setDirection(0,true)||!ioe.setHighImpedance(0,false)||!ioe.digitalWrite(0,true))){fault="CAP SWITCH";return false;}
 pinMode(12,OUTPUT);digitalWrite(12,HIGH);bus.begin(40,39,14,5); // the SD card shares this bus: keep it out
 const Profile& p=PROFILES[profile_];
 if(chip.begin(p.mhz,p.khz,p.sf,p.cr,NH::MESHCORE_SYNC,2,32,3.0f,true)!=RADIOLIB_ERR_NONE){fault="NO SX1262";return false;}
 if(chip.setDio2AsRfSwitch(true)!=RADIOLIB_ERR_NONE){fault="RF SWITCH";return false;}
 chip.setPacketReceivedAction(onPacket);return ready=true;
}
void Radio::entropy(uint8_t* out,size_t n){for(size_t i=0;i<n;++i)out[i]=ready?chip.randomByte():0;rx=false;}
bool Radio::listen(){irq=false;rx=chip.startReceive()==RADIOLIB_ERR_NONE;if(!rx)fault="RX START";else fault=nullptr;return rx;}
bool Radio::tune(){
 const Profile& p=PROFILES[profile_];rx=false;
 const bool ok=chip.standby()==RADIOLIB_ERR_NONE&&chip.setFrequency(p.mhz)==RADIOLIB_ERR_NONE&&chip.setBandwidth(p.khz)==RADIOLIB_ERR_NONE&&chip.setSpreadingFactor(p.sf)==RADIOLIB_ERR_NONE&&chip.setCodingRate(p.cr)==RADIOLIB_ERR_NONE;
 if(!ok){fault="TUNING";return false;}return listen();
}
void Radio::select(unsigned p){if(p>=PROFILE_COUNT||p==profile_)return;profile_=p;noise=0;if(ready&&!paused)tune();}
void Radio::pause(bool on){
 if(!ready||on==paused)return;paused=on;rx=false;irq=false;
 if(on){chip.standby();if(expander)ioe.digitalWrite(0,false);}else{if(expander)ioe.digitalWrite(0,true);tune();}
}
bool Radio::setRxBoostedGainMode(bool on){boosted=on;if(!ready)return false;const bool ok=chip.setRxBoostedGainMode(on)==RADIOLIB_ERR_NONE;rx=false;if(!paused)listen();return ok;}
int Radio::recvRaw(uint8_t* bytes,int size){
 if(!ready||paused)return 0;if(!rx){listen();return 0;}if(!irq)return 0;irq=false;
 const size_t n=chip.getPacketLength();int got=0;
 if(n&&n<=size_t(size)&&chip.readData(bytes,n)==RADIOLIB_ERR_NONE){rssi=chip.getRSSI();snr=chip.getSNR();++received;lastAt=millis();got=int(n);}else ++damaged;
 listen();return got;
}
uint32_t Radio::getEstAirtimeFor(int n){return ready&&n>0&&n<=255?uint32_t((chip.getTimeOnAir(size_t(n))+999)/1000):0;}
void Radio::loop(){ // the quietest reading of each minute is the noise floor
 const uint32_t now=millis();if(!rx||irq||now-floorAt<1000)return;floorAt=now;
 const float v=chip.getRSSI(false);if(!(v<0&&v>=-150))return;static int low=0;static uint32_t since=0;
 if(!noise||int(v)<low)low=int(v);if(!noise||now-since>=60000){noise=low;low=0;since=now;}
}
}
