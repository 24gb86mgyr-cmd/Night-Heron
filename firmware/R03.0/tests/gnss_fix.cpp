#include "../src/GnssFix.h"
#include <cassert>
#include <cstdio>
#include <initializer_list>
#include <string>
static std::string frame(std::string s){unsigned x=0;for(char c:s)x^=(unsigned char)c;char end[4];snprintf(end,sizeof end,"*%02X",x);return "$"+s+end;}
int main(){NH::GnssFix f;assert(!f.valid);auto a=frame("GNGGA,123519,4807.038,N,01131.000,E,1,08,0.9,545.4,M,46.9,M,,");assert(f.ingest(a.c_str(),100));assert(f.fresh(100));assert(f.satellites==8&&f.quality==1&&f.hasAlt&&f.hasHdop);assert(fabs(f.lat-48.1173)<.00001&&fabs(f.lon-11.5166667)<.00001);assert(!f.fresh(5101));a[12]='X';assert(!f.ingest(a.c_str(),200));auto b=frame("GPGGA,123520,,,,,0,00,99.9,,,,,,");assert(f.ingest(b.c_str(),300)&&!f.valid);auto c=frame("GPGGA,123521,4200.000,S,07100.000,W,1,05,1.2,10,M,,, ");assert(f.ingest(c.c_str(),400)&&f.valid&&f.lat==-42&&f.lon==-71);auto d=frame("GPGGA,123522,9060.000,N,07100.000,W,1,05,1.2,10,M,,, ");assert(f.ingest(d.c_str(),500)&&!f.valid);auto e=frame("GNGGA,123519,4807.038,N,01131.000,E,1,08,0.9,545.4,M,46.9,M,,");assert(f.ingest(e.c_str(),600));auto r=frame("GNRMC,123519,A,4807.038,N,01131.000,E,10.5,90.0,061226,,,A");assert(f.ingest(r.c_str(),700)&&f.motionFresh(700)&&f.speedKnots==10.5&&f.course==90);assert(!f.motionFresh(6000));auto g=frame("GPGSV,2,1,08,01,40,100,30");assert(f.ingest(g.c_str(),800)&&f.inView==8&&f.cn0Seen&&f.cn0Max==30&&f.cn0Count==1);auto v=frame("GNRMC,123520,V,,,,,,,061226,,,N");assert(f.ingest(v.c_str(),900)&&!f.valid&&!f.motion);auto sim=frame("GPGGA,123522,4200.000,N,07100.000,W,8,05,1.2,10,M,,,");assert(f.ingest(sim.c_str(),1000)&&!f.valid);
 // Field photo, 22 Dec: "USED 5" beside "VIEW 0". Each constellation sends its own GSV group and the
 // last one won, so an empty one hid the rest. The totals now span constellations.
 {NH::GnssFix m;unsigned total=9,best=9;assert(!m.viewTotal(0,total)&&!total&&!m.viewBest(0,best)&&!best);
 for(const char* q:{"GPGSV,3,1,09,01,40,100,31,02,20,050,28,03,60,200,34,04,10,300,","GPGSV,3,2,09,05,40,100,22,06,20,050,19","GPGSV,3,3,09,09,40,100,","BDGSV,1,1,02,21,40,100,26","GLGSV,1,1,00"})assert(m.ingest(frame(q).c_str(),1000));
 assert(m.inView==0);                                              // last sentence, unchanged for the CLI
 assert(m.viewTotal(1000,total)&&total==11);assert(m.viewBest(1000,best)&&best==34);
 assert(m.ingest(frame("GPGSV,1,1,03,01,40,100,20").c_str(),4000));  // a new group replaces that constellation only
 assert(m.viewTotal(4000,total)&&total==5&&m.viewBest(4000,best)&&best==26);
 assert(m.viewTotal(6001,total)&&total==3&&m.viewBest(6001,best)&&best==20);   // BeiDou has aged out
 assert(!m.viewTotal(9001,total)&&!m.viewBest(9001,best));}
 puts("PASS RMC motion, invalidation, GSV, GGA checksum, coordinates, fix invalidation and age");}
