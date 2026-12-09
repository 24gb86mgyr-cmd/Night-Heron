#pragma once
#include <stdint.h>
#include <stddef.h>
namespace NH {
struct PowerMonitor {
 int mv=0,lo=0,hi=0,average=0,lastDelta=0; uint32_t count=0; uint8_t caution=0,good=0; uint32_t interventions=0; float mean=0,m2=0;
 // Battery ADC trend, not a calibrated 3.3V rail. Relative drops only.
 void sample(int v){if(v<=0||v>5000)return;int prev=mv;mv=v;if(!count){lo=hi=average=v;mean=v;m2=0;count=1;return;}if(v<lo)lo=v;if(v>hi)hi=v;lastDelta=v-prev;int drop=average-v;average+=(v-average)/8;if(count<UINT32_MAX){++count;float delta=v-mean;mean+=delta/count;m2+=delta*(v-mean);}if(drop>=100||lastDelta<=-100){if(!caution)++interventions;caution=1;good=0;}else if(caution){if(drop<40&&lastDelta>-40){if(++good>=6){caution=0;good=0;}}else good=0;}}
 bool allow()const{return !caution;}
};
struct FaultRecord {uint32_t ms,seq;uint16_t code,mv;uint32_t detail;};
static_assert(sizeof(FaultRecord)==16,"fixed fault record");
struct FaultRing {static constexpr unsigned CAP=64;FaultRecord rows[CAP]{};uint32_t seq=0,dropped=0;unsigned first=0,count=0;void add(uint32_t now,uint16_t code,uint16_t mv,uint32_t detail){unsigned i=(first+count)%CAP;if(count==CAP){i=first;first=(first+1)%CAP;++dropped;}else ++count;rows[i]={now,++seq,code,mv,detail};}const FaultRecord& at(unsigned i)const{return rows[(first+i)%CAP];}};
}
