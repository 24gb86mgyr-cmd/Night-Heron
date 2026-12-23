#pragma once
#define internal_spk internal_spk,internal_imu
#define M5Cardputer CardputerBase
#include_next <M5Cardputer.h>
#undef M5Cardputer
#undef internal_spk
struct SimSpeaker{unsigned tones=0;void tone(int,int){++tones;}void setVolume(int){}};
struct SimBattery{int level=76,mv=3921;int getBatteryLevel(){return level;}int getBatteryVoltage(){return mv;}};
struct SimPager:SimCardputer{SimSpeaker Speaker;SimBattery Power;};
extern SimPager M5Cardputer;
