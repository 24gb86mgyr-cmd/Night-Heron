#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
namespace NHNdef {
// Original, non-credential text profile. Never sourced from a scanned tag.
constexpr char text[]="Night Heron lab";
constexpr size_t textLen=sizeof(text)-1;
constexpr size_t payloadLen=3+textLen;
constexpr size_t recordLen=4+payloadLen;
static_assert(recordLen+3<=48,"Type 2 test memory budget");
inline void makeProfile(uint8_t (&mem)[64],const uint8_t (&id)[7]) {
 memset(mem,0,sizeof mem);
 memcpy(mem,id,3);mem[3]=0x88^id[0]^id[1]^id[2];
 memcpy(mem+4,id+3,4);mem[8]=id[3]^id[4]^id[5]^id[6];mem[9]=0x48;
 mem[12]=0xe1;mem[13]=0x10;mem[14]=6;mem[15]=0x0f; // advertise read-only data
 mem[16]=3;mem[17]=recordLen;mem[18]=0xd1;mem[19]=1;
 mem[20]=payloadLen;mem[21]='T';mem[22]=2;mem[23]='e';mem[24]='n';
 memcpy(mem+25,text,textLen);mem[25+textLen]=0xfe;
}
}
