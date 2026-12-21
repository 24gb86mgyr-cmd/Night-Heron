// 4CAST settings record (FourCastSettings.h) and the client's status handling
// (FourCastClient.h), without a device. The client compiles against tests/fakes, which map
// lwip to POSIX sockets.
#include "../src/FourCastSettings.h"
#include "../src/FourCastClient.h"
#include <cassert>
#include <cstdio>
#include <cstring>
using namespace NHWeather;

int main(){
 // privateIPv4 must agree with the client's inet_pton-based rule on every case.
 const char* hosts[]={"10.0.0.67","10.0.0.190","192.168.1.20","172.16.0.1","172.31.255.255","10.255.255.255",
  "172.15.0.1","172.32.0.1","192.169.1.1","127.0.0.1","8.8.8.8","0.0.0.0","255.255.255.255","192.0.2.2",
  "10.0.0","10.0.0.67.1","10.0.0.256","10.0.0.-1","10..0.1","","10.0.0.67 ","10.0.0.67x","1000.0.0.1",
  " 10.0.0.1","10.0.0.1/24","0x0A.0.0.1"};
 for(const char* h:hosts){
  const bool mine=privateIPv4(h),client=Client::privateHost(h);
  if(mine!=client){printf("mismatch on '%s': settings %d client %d\n",h,mine,client);return 1;}
 }
 assert(privateIPv4("10.0.0.67")&&privateIPv4("192.168.1.20")&&privateIPv4("172.20.1.1"));
 assert(!privateIPv4("127.0.0.1")&&!privateIPv4("8.8.8.8")&&!privateIPv4(nullptr));

 // Defaults are valid and unconfigured; setters reject bad input without changing anything.
 Settings s;assert(s.valid()&&!s.host[0]&&!strcmp(s.zip,"02129")&&s.units=='F');
 assert(!s.setHost("8.8.8.8")&&!s.host[0]);
 assert(s.setHost("10.0.0.67")&&!strcmp(s.host,"10.0.0.67")&&s.valid());
 assert(!s.setZip("0212")&&!s.setZip("021290")&&!s.setZip("O2129")&&!strcmp(s.zip,"02129"));
 assert(s.setZip("90210")&&!strcmp(s.zip,"90210"));
 assert(!s.setUnits('K')&&s.units=='F'&&s.setUnits('C')&&s.units=='C'&&s.valid());

 // NVS round trip as raw bytes, then every corruption a stored record could carry is refused.
 unsigned char raw[sizeof s];memcpy(raw,&s,sizeof s);
 Settings back;memcpy(&back,raw,sizeof back);assert(back.valid()&&!memcmp(&back,&s,sizeof s));
 auto bad=[&](void(*f)(Settings&)){Settings x=s;f(x);return !x.valid();};
 assert(bad([](Settings& x){x.version=2;}));
 assert(bad([](Settings& x){x.reserved=1;}));
 assert(bad([](Settings& x){x.units='K';}));
 assert(bad([](Settings& x){memcpy(x.host,"8.8.8.8",8);}));
 assert(bad([](Settings& x){memset(x.host,'1',sizeof x.host);}));   // no terminator
 assert(bad([](Settings& x){memcpy(x.zip,"12a45",6);}));
 assert(bad([](Settings& x){memset(x.zip,'1',sizeof x.zip);}));     // no terminator
 Settings cleared=s;cleared.host[0]=0;assert(cleared.valid());       // unconfigured host is allowed

 // Gateway status line -> code, used to stop at once on permanent errors.
 Client c;
 auto code=[&](const char* line){c.frame=HttpFrame{};strncpy(c.frame.buf,line,HttpFrame::CAP);return c.httpStatus();};
 assert(code("HTTP/1.0 400 Bad Request\r\n")==400&&code("HTTP/1.1 403 Forbidden\r\n")==403);
 assert(code("HTTP/1.0 503 Service Unavailable\r\n")==503&&code("HTTP/1.0 200 OK\r\n")==200);
 assert(code("HTTP/2 200\r\n")==0&&code("garbage")==0&&code("HTTP/1.0 2x0 OK")==0&&code("")==0);
 // A user/guard cancel is not a failure; a failure is remembered until a success clears it.
 c.cancel("CANCELLED");assert(!c.lastFailed);
 c.fail("NEXUS UNREACHABLE");assert(c.lastFailed&&!strcmp(c.status,"NEXUS UNREACHABLE")&&c.phase==0&&c.fd<0);
 c.cancel("REQUEST CANCELLED / GUARD");assert(c.lastFailed);

 puts("PASS 4CAST settings: private-host rule matches client, record validation, NVS round trip, status codes, failure tracking");
}
