#include <cassert>
#include <cstdio>
#include <cstring>
#define PROGMEM
#include "../src/CarouselArt.h"
int main(){
 static_assert(NHCarousel::COUNT==12);
 static_assert(sizeof NHCarousel::artwork==221184);
 for(unsigned i=0;i<NHCarousel::COUNT;++i){
  unsigned lit=0; for(auto px:NHCarousel::artwork[i])if(px)++lit;
  assert(lit>100 && lit<NHCarousel::WIDTH*NHCarousel::HEIGHT);
  for(unsigned j=0;j<i;++j)assert(memcmp(NHCarousel::artwork[i],NHCarousel::artwork[j],sizeof NHCarousel::artwork[i]));
 }
 std::puts("PASS all twelve distinct non-empty RGB565 module images");
}
