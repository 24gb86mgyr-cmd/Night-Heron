// The short words mean the same thing everywhere, and nobody's own shortcuts are lost to them.
#include <cassert>
#include <cstdio>
#include <initializer_list>
#include "../src/Universal.h"
#include "../src/BitPirateModes.h"
using namespace NH;
static UserAliases mine;
static const char* means(const char* typed,unsigned mode=1){ // what the dispatcher would run
 static char b[128];assert(normalize(typed,b,sizeof b)&&simplify(b,sizeof b,mine));ListAsk a;if(listAsk(b,a))return b;
 assert(expand(b,sizeof b)&&mine.resolve(b,sizeof b));const char* m=scopedDiagnostic(mode,b);if(m!=b)snprintf(b,sizeof b,"%s",m);return b;
}
static bool is(const char* typed,const char* want,unsigned mode=1){const char* got=means(typed,mode);if(!strcmp(got,want))return true;printf("[%s] in mode %u is [%s], not [%s]\n",typed,mode,got,want);return false;}
int main(){
 for(unsigned mode:{1u,5u,13u,14u,24u,26u}){ // every mode there is
  assert(is("c",  "CONNECT",mode)&&is("connect","CONNECT",mode)&&is("ls","LS",mode)&&is("ls -a","LS -A",mode)&&is("ls -al","LS -AL",mode)&&is("ll","LS -L",mode)&&is("l","LS",mode));
  assert(is("h","HELP",mode)&&is("?","HELP",mode)&&is("q","EXIT",mode)&&is("d gps","DICT GPS",mode)&&is("h gps","DICT GPS",mode)&&is("help gps","DICT GPS",mode)&&is("man gps","DICT GPS",mode));
  assert(is("scan ble","BLE SCAN",mode)&&is("scan nfc","NFC SCAN",mode)&&is("scan wifi","SURVEY START",mode)&&is("scan 24","C5 WIFI SCAN24",mode)&&is("scan 5","C5 WIFI SCAN5",mode));
 }
 assert(is("s","STATUS")&&is("s","NETINFO",14)&&is("s","BLE STATUS",13)&&is("s","LORA STATUS",24)&&is("s","C5 STATUS",26)&&is("s","BUS INFO",5));
 assert(is("scan","SURVEY START")&&is("scan","SURVEY START",14)&&is("scan","BLE SCAN",13)&&is("scan","LORA RX",24)&&is("scan","C5 WIFI SCAN24",26));
 assert(is("x","STOP")&&is("stop","STOP")&&is("x","BLE CANCEL",13)&&is("x","LORA STOP",24)&&is("x","C5 CANCEL",26)&&is("x","SURVEY CANCEL",14));
 assert(is("ip","NETINFO")&&is("bat","POWER")&&is("free","MEMORY")&&is("ver","VERSION"));
 // One word never sends: nothing short reaches a transmit or write command.
 for(const auto& e:basics)if(*e.use){const char* m=means(e.use);assert(!strstr(m," TX")&&!strstr(m,"WRITE")&&!strstr(m,"EMU")&&!strstr(m,"TEXT"));}
 for(const auto& w:words){const char* m=means(w.word);assert(!strstr(m," TX")&&!strstr(m,"WRITE")&&!strstr(m,"EMU"));}
 // Every way to make a shortcut is the same command underneath.
 for(const char* s:{"g=gps start","g = gps start","alias g=gps start","alias g = gps start","alias set g gps start","alias set g=gps start"})assert(is(s,"ALIAS SET G GPS START"));
 assert(is("unalias g","ALIAS DEL G"));assert(is("lora text a=b","LORA TEXT A=B")&&is("lmsg x=1","LORA TEXT X=1")); // only a single name before the = makes a shortcut
 {char b[128]="G=";assert(simplify(b,sizeof b,mine)&&!strcmp(b,"G="));}
 // No synonym hides a real command, and all of them lead somewhere.
 for(const auto& w:words){for(const auto& e:dictionary)assert(strcmp(w.word,e.name)&&strcmp(w.word,e.alias));}
 // Yours win over a synonym, never over a basic.
 assert(mine.set("IP","GPS STATUS")&&is("ip","GPS STATUS"));assert(!mine.set("S","GPS STATUS")&&!mine.set("X","GPS STATUS")&&!mine.set("LS","GPS STATUS")&&!mine.set("SCAN","GPS STATUS"));assert(mine.del("IP"));
 // A saved table with a name that is now built in keeps all its other entries.
 {UserAliases t;assert(t.set("G","GPS START")&&t.set("K","LORA RX"));strcpy(t.entries[2].name,"X");strcpy(t.entries[2].target,"GPS STOP");strcpy(t.entries[3].name,"G");strcpy(t.entries[3].target,"GPS STOP");memset(t.entries[4].name,'A',sizeof t.entries[4].name);
  assert(!t.valid());t.repair();assert(t.valid()&&!strcmp(t.entries[0].name,"G")&&!strcmp(t.entries[1].name,"K")&&!*t.entries[2].name&&!*t.entries[3].name&&!*t.entries[4].name);}
 {char b[8]="LL";assert(simplify(b,sizeof b,mine));char c[4]="LL";assert(!simplify(c,sizeof c,mine));} // a result that does not fit is refused
 puts("PASS c, s, x, ls and the other basics in every mode, shortcuts made and kept");
}
