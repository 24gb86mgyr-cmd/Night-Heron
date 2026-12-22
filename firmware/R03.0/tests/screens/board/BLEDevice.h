#pragma once
#include <Arduino.h>
struct BLEAddress{String toString(){return "";}};
struct BLEAdvertisedDevice{const uint8_t* getPayload(){return nullptr;}size_t getPayloadLength(){return 0;}int getRSSI(){return -60;}BLEAddress getAddress(){return {};}String getName(){return "";}};
struct BLEAdvertisedDeviceCallbacks{virtual void onResult(BLEAdvertisedDevice)=0;virtual ~BLEAdvertisedDeviceCallbacks(){}};
struct BLEScanResults{};
struct BLEScan{void setActiveScan(bool){}void setInterval(int){}void setWindow(int){}void setAdvertisedDeviceCallbacks(BLEAdvertisedDeviceCallbacks*,bool,bool){}bool start(int,void(*)(BLEScanResults),bool){return true;}bool stop(){return true;}};
struct BLEDevice{static void init(const char*){}static BLEScan* getScan(){static BLEScan s;return &s;}};
