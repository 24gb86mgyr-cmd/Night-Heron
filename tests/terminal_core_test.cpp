#include "../firmware/MicroTerminal/TerminalCore.h"
#include <assert.h>
#include <string.h>
using namespace terminal10005;
static Command cmd(const char* text) { char b[100]; strcpy(b,text); return parse(b); }
int main() {
  assert(cmd("ping")==Command::Ping);
  assert(cmd("  StAtUs\t")==Command::Status);
  assert(cmd("PAGE DOWN")==Command::PageDown);
  assert(cmd("page up")==Command::PageUp);
  assert(cmd("PING extra")==Command::Unknown);
  assert(cmd("   ")==Command::Empty);
  assert(cmd("REFRESH 30")==Command::Unknown);
  assert(cmd("TAPE")==Command::Tape);
  assert(clampTop(-1,12,7)==0);
  assert(clampTop(99,12,7)==5);
  assert(clampTop(4,3,7)==0);
  assert(clampTop(99,0,0)==0);
  size_t count=0; const Quote* q=demoQuotes(count);
  assert(count==12 && !strcmp(q[0].symbol,"SPY"));
  LineReader r;
  assert(r.push('p')==InputResult::None);
  r.push('i');r.push('n');r.push('g');r.push('\r');
  assert(r.push('\n')==InputResult::Line);
  assert(parse(r.line())==Command::Ping);
  for(int i=0;i<97;++i) r.push('A');
  assert(r.push('\n')==InputResult::Rejected);
  r.push('x'); assert(r.push('\n')==InputResult::Line);
  assert(parse(r.line())==Command::Unknown);
  r.push('\x01');assert(r.push('\n')==InputResult::Rejected);
  for(int i=0;i<96;++i) r.push('A');
  assert(r.push('\n')==InputResult::Line);
  assert(strlen(r.line())==96);
  puts("PASS: 21 portable assertions");
}
