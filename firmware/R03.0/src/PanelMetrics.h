#pragma once
#include <stdint.h>
namespace NHPanel {
inline int batteryPercent(int value,bool fresh){return fresh&&value>=0&&value<=100?value:-1;}
inline int rssiPercent(int value,int floor,int ceiling){if(ceiling<=floor||value<=floor)return 0;if(value>=ceiling)return 100;return int((int64_t(value)-floor)*100/(int64_t(ceiling)-floor));}
inline int segmentFill(int percent,unsigned index,unsigned count,int width){if(percent<=0||!count||index>=count||width<=0)return 0;if(percent>100)percent=100;int64_t part=int64_t(percent)*count-int64_t(index)*100;if(part<=0)return 0;if(part>=100)return width;return int(part*width/100);}
inline unsigned secondsLeft(uint32_t now,uint32_t start,uint32_t duration){uint32_t elapsed=now-start;return elapsed>=duration?0u:unsigned((uint64_t(duration-elapsed)+999)/1000);}
}
