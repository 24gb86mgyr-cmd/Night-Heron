#pragma once
#include <stddef.h>
#include <stdint.h>
namespace NH {
// The body must remain valid until the prompt has drained.
class UsbReply {
 const char* next = nullptr;
 uint8_t chunk[64]{};
 size_t offset = 0, length = 0;
 bool prompt = false;
public:
 void begin(const char* body){ next=body; prompt=false; offset=length=0; }
 bool active() const { return next || offset<length; }
 template<typename Port> void pump(Port& port){
  int room=port.availableForWrite();
  if(room<=0 || !active())return;
  if(offset==length){
   offset=length=0;
   while(next && length+1<sizeof(chunk)){
    if(!*next){
     if(prompt){next=nullptr;break;}
     next="NH> ";prompt=true;continue;
    }
    if(*next=='\n')chunk[length++]='\r';
    chunk[length++]=static_cast<uint8_t>(*next++);
   }
  }
  size_t count=length-offset;
  if(count>static_cast<size_t>(room))count=static_cast<size_t>(room);
  if(count)offset+=port.write(chunk+offset,count);
 }
};
}
