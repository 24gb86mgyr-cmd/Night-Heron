#include "../src/PanelText.h"
#include <cassert>
#include <cstdio>
int main(){
 using namespace NH::Type;
 static_assert(SmallTerm.h+1==Term.h,"one pixel shorter");
 static_assert(SmallTerm.cap+1==Term.cap,"one pixel smaller cap");
 static_assert(sizeof SmallTermBits==100*90,"packed glyph count");
 bool ink=false;for(unsigned i=0;i<90;++i)ink|=SmallTerm.bits[(int('A')-32)*90+i]!=0;assert(ink);
 puts("PASS smaller terminal face and geometry");
}
