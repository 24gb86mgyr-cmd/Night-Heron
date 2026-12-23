// BEACON: the logic in Beacon.h, then the real main.cpp against a simulated board and radio.
#include "../src/main.cpp"
#include "../../R03.0/src/RadioDraft.h"
#undef NDEBUG
#include <cassert>
using namespace NH::Beacon;
static void run(uint32_t ms){const uint32_t end=simNow+ms;while(int32_t(end-simNow)>0)loop();}
static void press(uint32_t held=120){simDown=true;run(held);simDown=false;run(120);}
static void hear(const std::string& s,int code=0){air.incoming=s;air.readCode=code;air.irq();run(20);}
static bool shows(const char* s){for(auto& r:simRows)if(r.find(s)!=std::string::npos)return true;return false;}
static void sentOK(){air.irq();run(20);}
int main(){
 // Same radio settings as PHOSPHOR's BENCH TX preset, taken from its own table.
 NH::RadioProfile p;assert(benchProfile(p)&&p.khz==915000&&p.bw==500&&p.sf==9&&p.cr==7&&p.sync==0x12&&p.preamble()==8&&p.txProfile());

 // Held at power-on: BOOT is also the button. It must not count until it has been released.
 simDown=true;setup();run(500);assert(!node.guard.armed);simDown=false;run(200);
 assert(air.mhz==915.0f&&air.bw==500&&air.sf==9&&air.cr==7&&air.sync==0x12&&air.preamble==8&&air.power==2&&!air.ldo&&air.tcxo>1.79f&&air.tcxo<1.81f);
 assert(air.pins[0]==8&&air.pins[1]==14&&air.pins[2]==12&&air.pins[3]==13&&air.receiving&&shows("LISTENING")&&air.sent.empty());

 // A full PHOSPHOR draft arrives whole and fills exactly one page.
 NH::RadioDraft d;NH::TxGuard g;const char* t="On my way to the pier now, ETA ten minutes, bring a rope";d.edit(g);for(const char* c=t;*c;++c)d.append(*c);d.review(g);g.arm(simNow);uint8_t wire[56];assert(d.stage(g,simNow,p,false,wire,sizeof wire)&&d.length==56);
 hear(std::string(reinterpret_cast<char*>(wire),d.length));assert(node.heard==1&&!strcmp(node.text,t));assert(simRows[0]+simRows[1]+simRows[2]+simRows[3]==t);run(3100);assert(shows("HEARD 1")&&shows("-42 dBm")&&shows("SNR 9.5"));
 assert(Serial.out.find("RX n=1 rssi=-42.0 snr=9.5 bad=0 text=\"On my way")!=std::string::npos&&air.receiving&&air.sent.empty());   // hearing never answers by itself
 hear("a\"b\\c\nRX n=9");assert(!strcmp(node.text,"a\"b\\c.RX n=9")&&Serial.out.find("text=\"a\\\"b\\\\c.RX n=9\"\n")!=std::string::npos);   // a packet cannot fake a log line
 hear("",0);assert(node.heard==3&&shows("(EMPTY)"));hear(std::string(255,'z'));assert(strlen(node.text)==56);hear("x",-7);assert(node.bad==1&&node.heard==4&&air.receiving);

 // One press arms and says so. It lapses after 30 s.
 press();assert(shows("TX ARMED")&&shows("PRESS TO SEND")&&air.sent.empty());run(30100);assert(!shows("ARMED")&&air.sent.empty());
 press();assert(node.guard.armed);run(30100);assert(!node.guard.armed);simNow+=0u-30000u;assert(!node.guard.available(simNow));press(10);assert(!node.guard.armed);   // over for good, also after the clock wraps
 // Two presses send one packet. Holding the button sends no more.
 press();simDown=true;run(400);assert(air.sent.size()==1&&shows("SENDING"));assert(air.sent[0]=="BEACON 1 / HEARD 4 / LAST -42 dBm"&&air.sent[0].size()<=56);sentOK();run(9000);assert(air.sent.size()==1&&node.sent==1&&air.receiving);simDown=false;run(200);
 // 10 s between packets, then it can be armed again.
 run(1000);press();press();const uint32_t first=air.at[0];run(100);while(air.sent.size()==1)press();assert(air.at[1]-first>=10000);sentOK();assert(shows("SENT WAIT")||node.heard);
 press();press();assert(air.sent.size()==2);
 // USB can ask for status and nothing else. A click shorter than 30 ms is ignored.
 run(11000);Serial.out.clear();Serial.in="?\nLORA TEXT hi\nY\n";run(200);assert(Serial.out.find("BEACON khz=915000 bw=500 sf=9 cr=4/7 sync=12 preamble=8 dbm=2")==0&&air.sent.size()==2&&!node.guard.armed);
 press(10);assert(!node.guard.armed);
 // A send that never finishes returns to listening.
 press();press();assert(air.sent.size()==3&&node.sending);run(5200);assert(!node.sending&&air.receiving&&node.sent==2);
 // Random presses and packets: never two sends within 10 s, never a row wider than the display.
 uint32_t seed=7;auto next=[&](uint32_t n){seed=seed*1664525u+1013904223u;return (seed>>8)%n;};
 for(int i=0;i<4000;++i){press(20+next(200));if(node.sending&&next(5))sentOK();if(!next(3))hear(std::string(next(80),char(32+next(95))),next(9)?0:-7);run(next(4000));for(auto& r:simRows)assert(r.size()<=COLS);}
 for(size_t i=1;i<air.at.size();++i)assert(air.at[i]-air.at[i-1]>=10000);assert(air.sent.size()>100);
 // The clock wrapping after 49 days changes none of that.
 simNow=UINT32_MAX-5000;node.guard=NH::TxGuard{};node.sending=false;const size_t n=air.sent.size();press();run(8000);press();assert(air.sent.size()==n+1);sentOK();press();press();assert(air.sent.size()==n+1);
 // A radio that does not start shows its code and can never send.
 node=Node{};button=Button{};air.beginCode=-2;setup();run(50);assert(shows("RADIO FAULT")&&shows("START CODE -2"));press();press();assert(air.sent.size()==n+1);
 puts("PASS BEACON: PHOSPHOR's bench profile, whole drafts, two-press single send, 10 s pause, USB cannot transmit, faults");
}
