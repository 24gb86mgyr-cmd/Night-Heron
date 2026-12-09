#include "../src/UsbReply.h"
#include <cassert>
#include <string>
struct Port {
 std::string bytes;
 int tick=0;
 int availableForWrite(){return ++tick%7?32:0;}
 size_t write(const uint8_t* buf,size_t n){
  size_t accepted=tick%5?std::min<size_t>(n,3):0;
  bytes.append(reinterpret_cast<const char*>(buf),accepted);return accepted;
 }
};
int main(){
 for(unsigned size=0;size<=2047;++size){
  Port p;NH::UsbReply reply;
  std::string body(size,'x'),expected;
  for(unsigned i=0;i<size;i+=23)body[i]='\n';
  for(char c:body){if(c=='\n')expected+='\r';expected+=c;}
  reply.begin(body.c_str());
  for(int i=0;reply.active() && i<6000;++i)reply.pump(p);
  assert(!reply.active() && p.bytes==expected+"NH> ");
 }
}
