#pragma once
#include <BLEDevice.h>
#include <BLEScan.h>
#include <atomic>
// Explicit passive survey, RAM-only, capped table. No connections or advertising.
namespace BenchBle {
struct Entry {char address[24]{}; char name[25]{}; int rssi=0;};
static Entry entries[16]; static unsigned count=0, reports=0; static bool full=false;
static portMUX_TYPE mux=portMUX_INITIALIZER_UNLOCKED;
static std::atomic<bool> accepting{false}, complete{false};
static BLEScan* scan=nullptr; static bool running=false, fault=false; static uint32_t began=0;
static const char* status="IDLE";
static bool peerSeen=false;static uint32_t peerAt=0;static int peerRssi=0;static std::atomic<bool> background{false};
// 128-bit service-data AD type, little-endian UUID on the air. Observation, not authentication.
static bool sentinelAdvertisement(BLEAdvertisedDevice& dev){const uint8_t uuid[]={0x01,0x90,0x1c,0x73,0x52,0xd6,0x13,0x8a,0x9a,0x4b,0xc0,0x7a,0x01,0x21,0x4e,0x5c};const uint8_t* p=dev.getPayload();size_t n=dev.getPayloadLength();if(!p)return false;for(size_t i=0;i<n;){size_t len=p[i];if(!len||len>n-i-1)break;if(len==25&&p[i+1]==0x21&&!memcmp(p+i+2,uuid,16))return true;i+=len+1;}return false;}
void peerText(char* b,size_t cap,uint32_t now){portENTER_CRITICAL(&mux);bool seen=peerSeen;uint32_t at=peerAt;int rssi=peerRssi;portEXIT_CRITICAL(&mux);if(!seen)snprintf(b,cap,"BLE NOT OBSERVED");else snprintf(b,cap,"BLE %s %d dBm / %lus",now-at<=45000?"SEEN":"STALE",rssi,(unsigned long)(now-at)/1000);}

class Observer: public BLEAdvertisedDeviceCallbacks {
 void onResult(BLEAdvertisedDevice dev) override {
  if(!accepting.load())return;
  if(sentinelAdvertisement(dev)){portENTER_CRITICAL(&mux);peerSeen=true;peerAt=millis();peerRssi=dev.getRSSI();portEXIT_CRITICAL(&mux);}if(background.load())return;
  Entry e; snprintf(e.address,sizeof e.address,"%s",dev.getAddress().toString().c_str());
  auto name=dev.getName();size_t n=0;for(size_t i=0;i<name.length()&&n<sizeof(e.name)-1;++i){unsigned char c=name[i];e.name[n++]=(c>=32&&c<=126)?c:'.';}e.rssi=dev.getRSSI();
  portENTER_CRITICAL(&mux);
  if(accepting.load()) {++reports;unsigned i=0;for(;i<count;++i)if(!strcmp(entries[i].address,e.address))break;
   if(i<count){entries[i].rssi=e.rssi;if(e.name[0])memcpy(entries[i].name,e.name,sizeof e.name);}
   else if(count<16)entries[count++]=e;else full=true;}
  portEXIT_CRITICAL(&mux);
 }
};
static Observer observer;
void done(BLEScanResults){accepting.store(false);complete.store(true);}
void start(bool automatic=false){
 if(running||fault)return;
 if(!scan){BLEDevice::init("");scan=BLEDevice::getScan();if(!scan){fault=true;status="INIT FAILED; REBOOT";return;}
  scan->setActiveScan(false);scan->setInterval(100);scan->setWindow(50);scan->setAdvertisedDeviceCallbacks(&observer,true,true);}
 background.store(automatic);if(!automatic){portENTER_CRITICAL(&mux);count=reports=0;full=false;portEXIT_CRITICAL(&mux);}
 complete.store(false);accepting.store(true);began=millis();
 if(!scan->start(5,done,false)){accepting.store(false);status="SCAN START FAILED; REBOOT";fault=true;return;}
 running=true;status=automatic?"C5 DISCOVERY 5s":"PASSIVE SCAN 5s";dirty=true;
}
void cancel(){if(!running)return;accepting.store(false);bool ok=scan->stop();running=false;fault=true;status=ok?"CANCELLED; REBOOT TO RESCAN":"STOP FAILED; REBOOT";dirty=true;}
void tick(uint32_t now){if(!running)return;if(complete.load()){running=false;status=background.load()?"C5 DISCOVERY COMPLETE":"COMPLETE";background.store(false);dirty=true;}else if(now-began>8000){cancel();status="SCAN TIMEOUT; REBOOT";}}
}
