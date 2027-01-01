#include <cassert>
#include <string>
#include <cstring>
#include <cstdio>
#define HIGH 1
#define OUTPUT 1
#define FILE_APPEND 1
#define FILE_READ 2
void pinMode(int,int){}
void digitalWrite(int,int){}
namespace NHMesh {bool busy=false;bool active(){return busy;}}
namespace BenchRadio {bool switchEnabled=false,fault=false,busy=false;bool active(){return busy;}static bool spiStarted=false;struct Bus{void begin(int,int,int,int){}}capSPI;}
static std::string data;
static bool corrupt=false,failWrite=false,failTruncate=false;
static size_t shortWrite=size_t(-1);
struct File {
 size_t pos=0;
 operator bool()const{return true;}
 size_t size(){return data.size();}
 void flush(){}void close(){}
 bool seek(size_t n){pos=n;return pos<=size();}
 bool truncate(uint32_t n){if(failTruncate||n>data.size())return false;data.resize(n);if(pos>n)pos=n;return true;}
 size_t write(const unsigned char* s,size_t n){if(failWrite)return 0;if(shortWrite<n){n=shortWrite;shortWrite=size_t(-1);}data.append((const char*)s,n);return n;}
 size_t read(unsigned char* s,size_t n){assert(pos+n<=size());memcpy(s,data.data()+pos,n);if(corrupt)*s^=1;return n;}
};
struct Sd {
 bool present=false,mounted=false;
 bool begin(int cs,BenchRadio::Bus&,int){assert(cs==12);return mounted=present;}
 void end(){mounted=false;}
 bool exists(const char*){return true;}
 bool mkdir(const char*){return true;}
 File open(const char*,int){assert(mounted);return {};}
} SD;
#include "../src/FaultStorage.h"
using namespace NH;
int main(){
 FaultRing ring;FaultStorage log;
 for(unsigned i=0;i<70;++i)ring.add(i,6,3300,i);
 log.tick(11000,ring,1,true);assert(nvs.empty());
 log.cycle(1);assert(!log.apply(false)&&log.target==FaultStorage::Ram);
 assert(log.apply(true));FaultStorage reboot;reboot.load();assert(reboot.target==FaultStorage::Flash);
 nvs.clear(); // single-key Preferences fake, now exercising events
 log.tick(11000,ring,1,false);assert(nvs.empty());
 nvsOK=false;log.tick(11000,ring,1,true);assert(!log.saved);
 nvsOK=true;log.tick(21000,ring,1,true);assert(log.saved==70&&log.missed==6);
 FaultStorage::History h{};
 assert(FaultStorage::history(h)&&h.count==16&&h.rows[0].fault.seq==55);
 FaultRing next;next.add(1,1,3333,2);
 reboot.tick(11000,next,2,true);
 assert(FaultStorage::history(h)&&h.rows[15].boot==2&&h.rows[14].fault.seq==70);
 log.cycle(1);assert(log.apply(true));log.tick(32000,ring,1,true);
 assert(!log.saved&&!SD.mounted&&!strcmp(log.status,"SD MOUNT FAILED"));
 SD.present=true;
 for(auto flag:{&BenchRadio::busy,&BenchRadio::switchEnabled,&BenchRadio::fault,&NHMesh::busy}){
  *flag=true;SharedSd sd;assert(!sd.begin()&&!SD.mounted);*flag=false;
 }
 failWrite=true;log.tick(42000,ring,1,true);
 assert(!log.saved&&!SD.mounted&&data.empty());
 failWrite=false;shortWrite=3;log.tick(53000,ring,1,true);
 assert(!log.saved&&data.empty()&&!strcmp(log.status,"SD WRITE FAILED"));
 log.tick(64000,ring,1,true);
 assert(log.saved==14&&log.missed==6&&!SD.mounted&&data.find("1,7,6,6,3300,6\n")==0);
 auto kept=data;
 shortWrite=3;log.tick(75000,ring,1,true);
 assert(log.saved==14&&data==kept&&!strcmp(log.status,"SD WRITE FAILED"));
 auto size=data.size();log.tick(75001,ring,1,true);assert(data.size()==size);
 corrupt=true;log.tick(86000,ring,1,true);assert(log.saved==14&&!SD.mounted&&data.size()==size);
 data.resize(256*1024);log.tick(96000,ring,1,true);
 assert(log.saved==14&&!SD.mounted&&!strcmp(log.status,"SD LOG FULL"));
 puts("PASS fault persistence, rollover, power hold, SD retries, verification and capacity");
}
