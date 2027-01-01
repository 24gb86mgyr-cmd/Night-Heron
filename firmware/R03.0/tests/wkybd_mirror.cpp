#include "../src/WkybdMirror.h"
#include <cassert>
#include <cstring>
using namespace NHWkybd;
using namespace NHLink;
static Display line(uint8_t row,const char* text){
 Display d{};d.op=DisplayOp::Line;d.row=row;d.length=uint8_t(strlen(text));
 memcpy(d.text,text,d.length);return d;
}
int main(){
 Mirror m;
 assert(m.rows()==MirrorRows);
 assert(m.blank());
 const uint32_t initial=m.revision();
 assert(m.apply(line(0,"HIZ> NH HELP")));
 assert(!m.blank()&&m.revision()!=initial);
 assert(!strcmp(m.row(0).text,"HIZ> NH HELP")&&m.row(0).length==12);
 // Repeating an identical row is idempotent and does not churn redraws.
 const uint32_t stable=m.revision();
 assert(m.apply(line(0,"HIZ> NH HELP"))&&m.revision()==stable);
 assert(m.apply(line(3,"READY")));
 assert(!strcmp(m.row(3).text,"READY"));
 // Out-of-contract rows are ignored, never rendered or stored.
 Display bad=line(0,"X");bad.row=MirrorRows;assert(!m.apply(bad));
 bad=line(0,"X");bad.text[0]=char(0x7f);assert(!m.apply(bad));
 // A zero-length Line is the contract's way to blank one row, so it is
 // accepted and clears only that row rather than being treated as junk.
 bad=line(0,"");const uint32_t before=m.revision();
 assert(m.apply(bad)&&m.row(0).length==0&&m.revision()!=before);
 assert(!strcmp(m.row(3).text,"READY"));
 assert(m.apply(line(0,"HIZ> NH HELP")));
 assert(!strcmp(m.row(0).text,"HIZ> NH HELP"));
 // Clear is explicit and bounded.
 Display clear{};clear.op=DisplayOp::Clear;
 assert(m.apply(clear)&&m.blank());
 assert(!m.row(MirrorRows).length);
 // A record that arrives after consent is withdrawn is not stored.
 assert(m.apply(line(1,"SECRET")));
 assert(!m.admit(false,line(1,"LATE")));
 assert(!strcmp(m.row(1).text,"SECRET"));
 assert(m.admit(true,line(1,""))&&m.row(1).length==0);
 assert(!strcmp(m.row(1).text,""));
}
