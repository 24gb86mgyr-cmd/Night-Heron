// End-to-end driver: the ADV's own 4CAST client (src/FourCastClient.h + FourCast2.h), built for
// the host and run against a real NEXUS 4CAST gateway (nexus/nh_nexus/fourcast.py).
// Only connect() is redirected: the client still validates and addresses the configured
// private HOST on port 8788 (both recorded below), but the socket reaches 127.0.0.1:<port>.
// Lives in tests/e2e/ so test-native.sh does not pick it up; nexus/tests/test_fourcast_adv_e2e.py
// builds and drives it.
//   fourcast_client <host> <gateway port> <zip> <C|F> [timeout ms]
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <thread>

static uint16_t gatewayPort=0;
static int connects=0;
static char targetIp[INET_ADDRSTRLEN]="";
static unsigned targetPort=0;
static int redirectConnect(int fd,const sockaddr* a,socklen_t){
 sockaddr_in r=*reinterpret_cast<const sockaddr_in*>(a);
 ++connects;inet_ntop(AF_INET,&r.sin_addr,targetIp,sizeof targetIp);targetPort=ntohs(r.sin_port);
 r.sin_addr.s_addr=htonl(INADDR_LOOPBACK);r.sin_port=htons(gatewayPort);
 return ::connect(fd,reinterpret_cast<sockaddr*>(&r),sizeof r);
}
#define connect redirectConnect
#include "../../src/FourCastClient.h"
#undef connect

static uint32_t millisNow(){
 using namespace std::chrono;
 static const auto t0=steady_clock::now();
 return uint32_t(duration_cast<milliseconds>(steady_clock::now()-t0).count());
}

int main(int argc,char** argv){
 if(argc<5){fprintf(stderr,"usage: %s host port zip C|F [timeout_ms]\n",argv[0]);return 2;}
 gatewayPort=uint16_t(atoi(argv[2]));
 const uint32_t limit=argc>5?uint32_t(atol(argv[5])):60000u;
 NHWeather::Client c;
 const uint32_t t0=millisNow();
 const bool started=c.start(argv[1],argv[3],argv[4][0],t0);
 printf("started=%d\n",started?1:0);
 while(started&&c.phase&&uint32_t(millisNow()-t0)<limit){
  c.tick(millisNow());
  std::this_thread::sleep_for(std::chrono::milliseconds(5));
 }
 const uint32_t now=millisNow();
 const auto& v=c.view;
 printf("status=%s\nfailed=%d\nphase=%u\nattempts=%u\nconnects=%d\ntarget=%s:%u\nelapsed_ms=%u\n",
  c.status,c.lastFailed?1:0,unsigned(c.phase),unsigned(c.attempts),connects,targetIp,targetPort,unsigned(now-t0));
 printf("valid=%d\nlocation=%s\nunits=%c\ntemp=%d\nstale=%d\nold=%d\nage=%u\nnh=%u\nnd=%u\nalerts=%d\nhas_alerts=%d\nplace=%s\n",
  v.valid?1:0,v.location,v.units,int(v.temp),v.stale?1:0,v.old(now)?1:0,unsigned(v.ageSeconds(now)),
  unsigned(v.nh),unsigned(v.nd),int(v.alertCount),v.hasAlerts?1:0,v.place);
 return 0;
}
