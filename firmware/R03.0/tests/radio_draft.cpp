#include "../src/RadioDraft.h"
#include <cassert>
int main(){
 NH::RadioDraft d; NH::RadioProfile p; NH::TxGuard g; uint8_t bytes[56]{};
 auto stage=[&](uint32_t now,bool busy=false){return d.stage(g,now,p,busy,bytes,sizeof bytes);};
 g.arm(1);d.edit(g);assert(!g.armed);
 d.append(' ');d.review(g);assert(!d.ready());d.edit(g);d.erase();d.erase();
 for(char c:"T.,;/ Mixed S")d.append(c);
 assert(!strcmp(d.data,"T.,;/ Mixed S")&&!stage(20));
 d.review(g);g.arm(100);assert(!stage(101)&&g.armed);
 p.bw=500;assert(!stage(102,true)&&g.armed);
 assert(!stage(30100)&&d.ready());
 g.arm(31000);assert(stage(31001)&&!memcmp(bytes,d.data,d.length)&&!stage(31002));
 g.arm(31003);assert(!stage(41000)&&stage(41001));
 d.edit(g);for(int i=0;i<70;i++)d.append('Z');
 assert(d.length==56&&d.data[56]==0);d.review(g);g.arm(51001);
 assert(!d.stage(g,51002,p,false,bytes,55)&&g.armed&&stage(51002));
 puts("PASS radio draft");
}
