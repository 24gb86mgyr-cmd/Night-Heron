#include "../src/MeshSessionPolicy.h"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
static void hearsMeshCore(){ // the radio is opened on MeshCore's own channel, and the value is not typed twice
 assert(NH::MESHCORE_SYNC==0x12);std::ifstream f("src/MeshCoreInstrument.h");std::stringstream s;s<<f.rdbuf();const std::string t=s.str();
 assert(t.find("7,5,NH::MESHCORE_SYNC,2,32,")!=std::string::npos);assert(t.find("0x2B")==std::string::npos&&t.find("0x2b")==std::string::npos);
}
int main(){hearsMeshCore();NH::MeshSessionPolicy p;
p.begin(false,0xfffffff0u,true);assert(p.live(180000)&&p.pager);assert(!p.arm(180001,true,true)&&!p.reserve(180002,1));
p.stop();assert(!p.live(180003)&&!p.pager);
p.begin(true,0,true);assert(!p.pager&&!p.live(120000));
p.begin(false,0);assert(!p.live(120000));
p.begin(false,100);assert(!p.arm(101,true,true));assert(!p.reserve(101,1));p.stop();assert(!p.live(102));
p.begin(true,0xfffffff0u);assert(!p.arm(2,false,true));assert(!p.arm(2,true,false));assert(p.arm(2,true,true));assert(!p.arm(3,true,true));assert(!p.reserve(4,0));assert(p.reserve(4,1000));assert(!p.reserve(5,2001));assert(p.reserve(6,2000));assert(!p.allowed(7));p.stop();
p.begin(true,0);assert(p.arm(0,true,true));assert(!p.allowed(90000));assert(!p.live(120000));
p.begin(true,0);assert(p.arm(0,true,true));for(int i=0;i<12;i++)assert(p.reserve(i,1));assert(!p.reserve(13,1));puts("PASS MeshCore RX-only, arm, timeout, wrap, airtime and frame guards");}
