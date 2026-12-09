#pragma once
#include <stddef.h>
#include <stdint.h>
namespace NH {
constexpr size_t MAX_LINE=127;
enum class LineEvent {None, Empty, Command, Invalid};
struct LineInput {
 char line[MAX_LINE+1]{}; size_t n=0; bool invalid=false, cr=false;
 LineEvent push(int c){
  if(c=='\n'&&cr){cr=false;return LineEvent::None;}
  cr=c=='\r';
  if(c=='\r'||c=='\n'){
   line[n]=0;auto e=invalid?LineEvent::Invalid:n?LineEvent::Command:LineEvent::Empty;
   n=0;invalid=false;return e;
  }
  if(c==8||c==127){if(n&&!invalid)--n;return LineEvent::None;}
  if(c>=32&&c<=126&&n<MAX_LINE&&!invalid)line[n++]=char(c);else invalid=true;
  return LineEvent::None;
 }
};
constexpr uint32_t BOOT_MS=15000,IDLE_MS=60000;
enum class Screen {Boot,Status,Idle};
inline Screen screen(uint32_t now,uint32_t boot,uint32_t activity){
 if(uint32_t(now-boot)<BOOT_MS)return Screen::Boot;
 return uint32_t(now-activity)>=IDLE_MS?Screen::Idle:Screen::Status;
}
}
