#include "../src/C5Frame.h"
#include <cassert>
#include <cstdio>
using namespace NH;
void feed(C5Frame& f,const char* s){while(*s)f.push(*s++);}
int main(){C5Frame f;f.reset("12345678",true);feed(f,"BANNER\r\n@C5 BEGIN wrong\n@C5 BEGIN 12345678\r\nPONG FROM ESP32-C5\r\n@C5 END 12345678\n");assert(f.done&&!f.error&&f.pong);f.reset("12345678",true);feed(f,"@C5 BEGIN 12345678\nNO\n@C5 END 12345678\n");assert(!f.done&&f.error);f.reset("12345678",false);feed(f,"@C5 BEGIN 12345678\nINFO\n@C5 END deadbeef\n");assert(!f.done&&f.error);f.reset("12345678",false);feed(f,"@C5 BEGIN 12345678\npartial\n");assert(!f.done&&!f.error);f.reset("12345678",false);for(int i=0;i<513;i++)f.push('x');assert(f.error);f.reset("12345678",false);feed(f,"@C5 BEGIN 12345678\n");for(int i=0;i<5000;i++)feed(f,"abc\n");feed(f,"@C5 END 12345678\n");assert(f.done&&f.truncated&&f.used==C5Frame::OUT);f.reset("12345678",false);for(unsigned i=0;i<=C5Frame::LIMIT;i++)f.push('\n');assert(f.error);f.reset("12345678",false);f.push(0);assert(f.error);assert(allowedC5("PING")&&allowedC5("CAPS")&&allowedC5("COMMANDS")&&allowedC5("WIFI SCAN5")&&!allowedC5("WIFI SCAN5; RESET")&&!allowedC5("SCAN")&&!allowedC5("PING\nSTATUS")&&!allowedC5("MODE BRIDGE"));assert(allowedC5("ZB STATUS")&&allowedC5("ZB SCAN")&&!allowedC5("ZB JOIN")&&!allowedC5("ZB"));
 // Stray-line capture: the first line before BEGIN is kept so the UI can show what the C5 really said.
 f.reset("12345678",false);feed(f,"ERR server busy; retry\n");assert(!f.done&&!f.error&&!f.begun&&!strcmp(f.stray,"ERR server busy; retry")&&f.total==23);
 f.reset("12345678",false);assert(!f.stray[0]&&f.total==0&&!f.begun);
 f.reset("12345678",false);feed(f,"first line\nsecond line\n");assert(!strcmp(f.stray,"first line"));
 f.reset("12345678",false);feed(f,"ERR request timeout or line too long; send @C5 <8hex> <command>\n");assert(strlen(f.stray)==40&&!strncmp(f.stray,"ERR request timeout or line too long; se",40));
 f.reset("12345678",false);feed(f,"bad\x01" "byte\n");assert(!strcmp(f.stray,"bad.byte"));
 f.reset("12345678",false);feed(f,"@C5 BEGIN 12345678\nbody\n");assert(f.begun&&!f.stray[0]);
 f.reset("12345678",false);feed(f,"junk\n");f.reset("12345678",false);assert(!f.stray[0]);
 puts("C5 framing, IDs, PONG, size bounds, NUL, allowlist and stray-line tests passed");}
