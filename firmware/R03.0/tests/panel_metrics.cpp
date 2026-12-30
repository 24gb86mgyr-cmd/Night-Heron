#include "../src/PanelMetrics.h"
#include "../src/Terminal.h"
#include <cassert>
#include <cstdio>
int main(){using namespace NHPanel;
 assert(batteryPercent(0,true)==0&&batteryPercent(100,true)==100);
 assert(batteryPercent(-1,true)==-1&&batteryPercent(101,true)==-1&&batteryPercent(70,false)==-1);
 assert(segmentFill(-1,0,10,7)==0&&segmentFill(0,0,10,7)==0&&segmentFill(100,9,10,7)==7);
 assert(segmentFill(55,5,10,10)==5&&segmentFill(55,6,10,10)==0);
 assert(segmentFill(75,0,0,7)==0&&segmentFill(75,10,10,7)==0);
 assert(rssiPercent(-100,-100,-30)==0&&rssiPercent(-65,-100,-30)==50&&rssiPercent(-20,-100,-30)==100);
 assert(secondsLeft(1000,0,600000)==599&&secondsLeft(600000,0,600000)==0&&secondsLeft(5,0xfffffffbu,1000)==1);
 static_assert(NH::LargeScrollback::COLS==38 && NH::LargeScrollback::VIEW==14,"Preserve PHOSPHOR NEON geometry");
 NH::LargeScrollback sc;sc.append("123456789012345678901234567890123456789",true);assert(sc.count==2&&strlen(sc.at(0))==38&&strlen(sc.at(1))==1&&sc.isInput(1));
 puts("PASS battery validity, segmented meter, RSSI, rollover countdown, larger terminal wrapping");
}
