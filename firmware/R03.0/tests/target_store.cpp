#include "../src/TargetStore.h"
#include <cassert>
#include <cstring>
#include <cstdio>
using namespace NHWkybd;
int main(){
 Target t{};
 // Strict dotted quad: no leading zeros, no spaces, exactly four fields.
 assert(parseIPv4("192.168.4.27",t)&&t.usable());
 assert(t.ip[0]==192&&t.ip[1]==168&&t.ip[2]==4&&t.ip[3]==27);
 assert(!parseIPv4("192.168.04.27",t));
 assert(!parseIPv4("192.168.4",t));
 assert(!parseIPv4("192.168.4.27.1",t));
 assert(!parseIPv4("192.168.4.256",t));
 assert(!parseIPv4(" 192.168.4.27",t));
 assert(!parseIPv4("192.168.4.27 ",t));
 assert(!parseIPv4("192.168.4.-1",t));
 assert(!parseIPv4("0.0.0.0",t));
 assert(!parseIPv4("255.1.2.3",t));
 assert(!parseIPv4("224.0.0.1",t));
 assert(!parseIPv4("127.0.0.1",t));
 assert(!parseIPv4("127.255.255.254",t));
 assert(!parseIPv4(nullptr,t));
 char text[16]{};
 assert(parseIPv4("10.0.11.9",t)&&formatIPv4(t,text,sizeof text)&&!strcmp(text,"10.0.11.9"));
 Target copy{};
 assert(decodeTarget(&t,sizeof t,copy)&&copy.same(t));
 uint8_t bad[sizeof(Target)]{};memset(bad,0xAA,sizeof bad);
 assert(!decodeTarget(bad,sizeof bad,copy));
 assert(!decodeTarget(&t,sizeof t-1,copy));
 Target corrupt=t;corrupt.magic=0;assert(!decodeTarget(&corrupt,sizeof corrupt,copy));
 corrupt=t;corrupt.version=2;assert(!decodeTarget(&corrupt,sizeof corrupt,copy));
 corrupt=t;corrupt.reserved=1;assert(!decodeTarget(&corrupt,sizeof corrupt,copy));
 corrupt=t;corrupt.ip[0]=0;assert(!decodeTarget(&corrupt,sizeof corrupt,copy));
 corrupt=t;corrupt.ip[0]=127;assert(!decodeTarget(&corrupt,sizeof corrupt,copy));
 corrupt=t;corrupt.padding=1;assert(!decodeTarget(&corrupt,sizeof corrupt,copy));
 char small[8]{};assert(!formatIPv4(t,small,sizeof small));
 assert(!t.same(Target{}));
 puts("PASS remembered target: strict parse, format, validated record");
}
