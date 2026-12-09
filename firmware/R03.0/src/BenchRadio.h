#pragma once
#include <SPI.h>
#include <RadioLib.h>
#include "GnssFix.h"
#include "RadioPolicy.h"
#include <utility/PI4IOE5V6408_Class.hpp>
// U201 legacy and U214 expander CAPs. No SD bus access elsewhere.
namespace BenchRadio {
static SPIClass capSPI(HSPI);
static Module module(5,4,3,6,capSPI,SPISettings(2000000,MSBFIRST,SPI_MODE0));
static SX1262 radio(&module);
static m5::PI4IOE5V6408_Class ioe(0x43,100000,&m5::In_I2C);
static bool ready=false,listening=false,transmitting=false,attempted=false,switchEnabled=false,expander=false,spiStarted=false,fault=false;
static volatile bool irq=false;
static uint32_t startAt=0,packets=0,rxErrors=0,txCount=0;static int16_t code=0,lastRxError=0;static unsigned lastBytes=0;static float rssi=0,snr=0;
static uint32_t lastSignalAt=0,signalSamples=0,rxElapsed=0;static float liveRssi=0;
static uint8_t payload[255]{},txData[56]{};static size_t txLen=0;
static const char* status="IDLE; LORA INIT";
static NH::RadioProfile profile;static NH::TxGuard txGuard;
void IRAM_ATTR onPacket(){irq=true;}
bool active(){return listening||transmitting;}
bool capBus(){return m5::In_I2C.getSDA()==8&&m5::In_I2C.getSCL()==9&&m5::In_I2C.scanID(0x43,100000);}
bool rfOn(){if(!expander)return true;switchEnabled=true;if(ioe.digitalWrite(0,true))return true;fault=true;return false;}
void stop(){
 if(listening)rxElapsed=millis()-startAt;
 if(ready||listening||transmitting||(fault&&spiStarted)){int16_t e=radio.standby();if(e!=RADIOLIB_ERR_NONE){code=e;fault=true;status="ERR RADIO STANDBY; REBOOT";}else status="STANDBY";}
 listening=transmitting=false;irq=false;
 if(switchEnabled){if(!ioe.digitalWrite(0,false)){fault=true;status="ERR RF SWITCH; REBOOT";}else switchEnabled=false;}
 if(fault)ready=false;dirty=true;
}
void init(){
 if(ready||fault)return;attempted=true;dirty=true;
 // Official examples distinguish U214 by its 0x43 IO expander. Absence alone is not proof of U201: SX1262 must also respond.
 expander=capBus();
 if(expander){if(!ioe.begin()||!ioe.setDirection(0,true)||!ioe.setHighImpedance(0,false)){fault=true;status="ERR CAP IOE SETUP; REBOOT";return;}if(!rfOn()){stop();return;}}
 if(!spiStarted){pinMode(12,OUTPUT);digitalWrite(12,HIGH);capSPI.begin(40,39,14,5);spiStarted=true;}
 code=radio.begin(profile.khz/1000.0f,float(profile.bw),profile.sf,profile.cr,profile.sync,2,profile.preamble(),3.0,true);
 if(code!=RADIOLIB_ERR_NONE){int16_t e=code;fault=true;stop();code=e;status="ERR SX1262 INIT; CHECK CAP / REBOOT";return;}
 ready=true;
 code=radio.setDio2AsRfSwitch(true);if(code!=RADIOLIB_ERR_NONE){fault=true;stop();status="ERR DIO2 RF SWITCH";return;}
 stop();if(ready)status=expander?"SX1262 READY / U214":"SX1262 READY / LEGACY";
}
void receive(){
 if(active())return;if(!ready)init();if(!ready)return;
 if(!rfOn()){stop();return;}
 irq=false;packets=rxErrors=lastBytes=0;signalSamples=rxElapsed=0;lastSignalAt=millis();lastRxError=0;rssi=snr=0;radio.setPacketReceivedAction(onPacket);code=radio.startReceive();
 if(code!=RADIOLIB_ERR_NONE){int16_t err=code;stop();code=err;status="ERR RX START";return;}
 startAt=millis();listening=true;status="RECEIVING";dirty=true;
}
void transmit(){
 if(active()||!txLen||!profile.txProfile())return;if(!ready)init();if(!ready){txLen=0;return;}
 if(!rfOn()){txLen=0;stop();return;}irq=false;radio.setPacketSentAction(onPacket);
 code=radio.startTransmit(txData,txLen);txLen=0;
 if(code!=RADIOLIB_ERR_NONE){int16_t err=code;stop();code=err;status="ERR TX START";return;}
 startAt=millis();transmitting=true;status="TX / ONE PACKET";dirty=true;
}
void tick(uint32_t now){
 if(transmitting){if(irq){irq=false;int16_t e=radio.finishTransmit();stop();code=e;if(e==RADIOLIB_ERR_NONE&&!fault){++txCount;status="TX COMPLETE (NO ACK)";}else status="ERR TX FINISH";}else if(now-startAt>=5000){stop();status="ERR TX TIMEOUT";}return;}
 if(!listening)return;if(now-startAt>=NH::RADIO_RX_MS){stop();if(!fault)status="RX COMPLETE / 120s";return;}
 if(!irq){if(now-lastSignalAt>=1000){lastSignalAt=now;float value=radio.getRSSI(false);if(std::isfinite(value)&&value<0&&value>=-150){liveRssi=value;++signalSamples;}dirty=true;}return;}irq=false;
 uint8_t b[255]{};size_t n=radio.getPacketLength();
 if(n>0&&n<=sizeof b){int16_t e=radio.readData(b,n);if(e==RADIOLIB_ERR_NONE){++packets;lastBytes=n;memcpy(payload,b,n);rssi=radio.getRSSI();snr=radio.getSNR();}else{++rxErrors;lastRxError=e;}}else ++rxErrors;
 code=radio.startReceive();if(code!=RADIOLIB_ERR_NONE){int16_t err=code;stop();code=err;status="ERR RX RESTART";}dirty=true;
}
}
namespace BenchGps {
static bool active=false;static uint32_t started=0,bytes=0,valid=0,bad=0,firstFix=0,lastSentence=0,lastDraw=0;static char line[128]{};static unsigned used=0;static bool overflow=false;
static const char* status="IDLE";static NH::GnssFix fix,lastFix;static bool hasLastFix=false;
void stop(){if(active){Serial1.end();active=false;status="COMPLETE";dirty=true;}}
void start(){if(active)return;bytes=valid=used=bad=firstFix=lastSentence=0;fix=NH::GnssFix{};overflow=false;Serial1.setRxBufferSize(2048);Serial1.begin(115200,SERIAL_8N1,15,13);started=millis();lastDraw=started;active=true;status="GNSS ACQUIRE / 10min";dirty=true;}
void tick(uint32_t now){if(!active)return;if(now-started>=NH::GPS_ACQUIRE_MS){stop();status="GNSS TIMEOUT";return;}
 for(unsigned i=0;i<1024&&Serial1.available();++i){char c=Serial1.read();++bytes;if(c=='$'){used=0;overflow=false;line[used++]=c;}else if(c=='\n'){
  if(!overflow&&used>4){line[used]=0;if(fix.ingest(line,now)){++valid;lastSentence=now;if(fix.fresh(now)){if(!firstFix)firstFix=now-started+1;if(!hasLastFix||lastFix.at!=fix.at){lastFix=fix;hasLastFix=true;}}}else ++bad;}else if(overflow)++bad;
  used=0;overflow=false;
 }else if(used&&c!='\r'){if(used+1<sizeof line)line[used++]=c;else overflow=true;}}
 if(now-lastDraw>=500){lastDraw=now;status=bytes==0&&now-started>=5000?"NO UART DATA; CHECK CAP":valid==0&&now-started>=5000?"UART DATA / NO VALID NMEA":fix.fresh(now)?"GNSS FIX": "GNSS ACQUIRE / 10min";dirty=true;}
}
}
