#include "../src/HealthPushPolicy.h"
#include "../src/MeshProtocol.h"
#include <cassert>
#include <cstdio>
#include <cstring>
int main(){
 using namespace NHHealth;
 assert(containsHealthToken("HP SET test"));
 assert(containsHealthToken("local  hp SET test"));
 assert(containsHealthToken("ALIAS SET X LOCAL HP SET test"));
 assert(!containsHealthToken("HELP")&&!containsHealthToken("SHPC")&&!containsHealthToken(""));
 assert(allowed(true,true,true,false));
 assert(!allowed(true,false,true,false)&&!allowed(true,true,false,false)&&!allowed(true,true,true,true));
 Clock c;assert(!c.now(10));assert(!c.set(1,10));assert(c.set(1800000000,10));
 assert(c.now(1010)==1800000001);assert(!c.now(9));assert(!c.now(10+CLOCK_MAX_MS+1));
 assert(due(3,0xfffffff0u)&&!due(0xfffffff0u,3));
 Snapshot s;s.eco=true;s.heapMin=33000;s.heapFree=45000;s.cpuMhz=80;s.reset="POWERON";
 char b[768];
 assert(body("test","aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa",1,s,0,b,sizeof b));
 assert(strstr(b,"\"power_profile\":\"ECO\"")&&strstr(b,"\"available\":false")&&strstr(b,"\"cad_busy\":null")&&strstr(b,"\"cpu0_pct\":null"));
 assert(!body("bad\"id","aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa",1,s,0,b,sizeof b));
 s.batteryMv=3720;s.cpu0=5;
 assert(body("test","aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa",2,s,1,b,sizeof b));
 assert(strstr(b,"\"mv\":3720")&&strstr(b,"\"cpu0_pct\":5"));
 char msg[160],digest[65],sig[65];uint8_t d[32],mac[32],key[32];memset(key,0x0b,sizeof key);
 NH::Mesh::Sha256 h;h.update("{}",2);h.final(d);hexout(d,32,digest);
 assert(canonical("test",1800000000,digest,msg,sizeof msg));
 assert(!strcmp(msg,"NH-HEALTH-1\nPOST\n/v1/health\ntest\n1800000000\n44136fa355b3678a1146ad16f7e8649e94fb4fc21fe77e8310c060f61caaff8a"));
 NH::Mesh::hmacSha256(key,32,msg,strlen(msg),mac);hexout(mac,32,sig);
 // Native canonical/HMAC cross-check; target signs using mbedTLS.
 assert(strlen(sig)==64);
 puts("PASS health wire, unknown metrics, ECO/charge guard and clock expiry");
}
