#include "../src/NdefBench.h"
#include <cassert>
int main(){uint8_t mem[64],id[7]={4,17,33,9,7,4,2};NHNdef::makeProfile(mem,id);
 assert(mem[3]==(0x88^4^17^33));assert(mem[8]==(9^7^4^2));
 assert(mem[12]==0xe1&&mem[14]==6&&mem[15]==15);
 assert(mem[16]==3&&mem[17]==NHNdef::recordLen&&mem[18]==0xd1);
 assert(mem[20]==NHNdef::payloadLen&&mem[21]=='T'&&mem[22]==2);
 assert(!memcmp(mem+25,NHNdef::text,NHNdef::textLen));
 assert(mem[25+NHNdef::textLen]==0xfe);assert(mem[63]==0);
}
