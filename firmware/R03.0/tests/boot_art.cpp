// Boot art is native-order RGB565. main.cpp art() passes it to M5GFX as lgfx::rgb565_t; as a plain
// uint16_t* M5GFX reads the bytes swapped, which put colored noise on the startup screen. If the art
// is ever regenerated in the other byte order, this fails instead of the panel.
#include "../src/BootArt.h"
#include <cassert>
#include <cstdio>
#include <cstdlib>
static unsigned rough(bool swap){
 // Summed difference between horizontal neighbours: low for a picture, high for noise.
 auto px=[&](unsigned i){uint16_t c=bootArt[i];return swap?uint16_t((c>>8)|(c<<8)):c;};unsigned sum=0;
 for(unsigned y=0;y<135;++y)for(unsigned x=1;x<240;++x){uint16_t a=px(y*240+x-1),b=px(y*240+x);sum+=unsigned(abs((a>>11)-(b>>11))+abs(((a>>5)&63)-((b>>5)&63))/2+abs((a&31)-(b&31)));}
 return sum;
}
int main(){
 static_assert(sizeof bootArt==240*135*2,"boot art must fill the panel");
 const unsigned native=rough(false),swapped=rough(true);
 assert(native*3<swapped*2);
 unsigned amber=0;for(uint16_t c:bootArt){unsigned r=c>>11,g=(c>>5)&63,b=c&31;if(r>=20&&g/2<r&&b<g/2)++amber;}assert(amber>300);
 printf("PASS boot art is native-order RGB565 (roughness %u, swapped %u)\n",native,swapped);
}
