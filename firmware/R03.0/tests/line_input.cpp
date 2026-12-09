#include "../src/LineInput.h"
#include <cassert>
#include <cstring>
#include <cstdio>
using namespace NH;
int main(){
 LineInput p;for(char c: "PING")if(c)assert(p.push(c)==LineEvent::None);assert(p.push('\r')==LineEvent::Command);assert(!strcmp(p.line,"PING"));assert(p.push('\n')==LineEvent::None);
 for(char c:"VERSIOX"){if(c)p.push(c);}p.push(8);p.push('N');assert(p.push('\n')==LineEvent::Command);assert(!strcmp(p.line,"VERSION"));
 for(int i=0;i<127;i++){p.push('A');}assert(p.push('\n')==LineEvent::Command);assert(strlen(p.line)==127);
 for(int i=0;i<128;i++){p.push('B');}assert(p.push('\n')==LineEvent::Invalid);p.push('X');assert(p.push('\n')==LineEvent::Command);assert(!strcmp(p.line,"X"));
 p.push(0x1b);p.push('P');assert(p.push('\r')==LineEvent::Invalid);assert(p.push('\n')==LineEvent::None);assert(p.push('\n')==LineEvent::Empty);
 assert(screen(14999,0,0)==Screen::Boot);assert(screen(15000,0,0)==Screen::Status);assert(screen(59999,0,0)==Screen::Status);assert(screen(60000,0,0)==Screen::Idle);assert(screen(60001,0,60001)==Screen::Status);
 assert(screen(1000,UINT32_MAX-999,UINT32_MAX-999)==Screen::Boot);
 puts("Parser and screen timing assertions passed");
}
