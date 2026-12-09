#pragma once
#include <stdint.h>
#include <stdio.h>
namespace NH {
// API capability detection: old M5Unified versions need not expose these methods.
template<class P> auto chargeCode(P& p,int)->decltype(int(p.getChargeState())) {return int(p.getChargeState());}
template<class P> int chargeCode(P&,long){return 0;}
template<class P> auto vbusMv(P& p,int)->decltype(int(p.getVBUSVoltage())) {return int(p.getVBUSVoltage());}
template<class P> int vbusMv(P&,long){return -1;}
inline const char* chargeText(int state){switch(state){case 1:return "CHARGING";case 2:return "NOT CHARGING";case 3:return "FULL";case 4:return "DISABLED";case 5:return "DISCHARGING";case 6:return "IDLE";default:return "UNKNOWN";}}
inline void uptimeText(uint64_t secs,char* b,size_t n){snprintf(b,n,"%llud %02uh %02um %02us",(unsigned long long)(secs/86400),unsigned(secs/3600%24),unsigned(secs/60%60),unsigned(secs%60));}
// Counters have the same unsigned width as the configured runtime stats clock.
template<class Counter> struct CpuWindow {Counter last=0,idle[2]{};bool primed=false;int percent[2]={-1,-1};void reset(){primed=false;percent[0]=percent[1]=-1;}void sample(Counter now,Counter i0,Counter i1){Counter dt=now-last,di[2]={Counter(i0-idle[0]),Counter(i1-idle[1])};for(unsigned i=0;i<2;++i)percent[i]=primed&&dt&&di[i]<=dt?int(100-uint64_t(di[i])*100/dt):-1;last=now;idle[0]=i0;idle[1]=i1;primed=true;}};
}
