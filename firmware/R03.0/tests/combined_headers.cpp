#include <cassert>
#include <cstdio>
#include <initializer_list>
#include "../src/SurveyRows.h"
#include "../src/RadioPolicy.h"
#include "../src/ScopedList.h"
#include "../src/Universal.h"
#include "../src/PowerReadings.h"
#include "../src/GnssFix.h"
struct NewPower{int getChargeState(){return 1;}int getVBUSVoltage(){return 5000;}};struct OldPower{};
int main(){using namespace NH;
 assert(surveyHexDigit('a')==10&&hexDigit('A')==10);
 {ListAsk a;assert(listAsk("LS",a)&&!a.all&&!a.details&&!a.named);assert(listAsk("LS -A",a)&&a.all&&!a.details);assert(listAsk("LS -L",a)&&!a.all&&a.details);
  for(const char* s:{"LS -AL","LS -LA","LS -A -L","LS -UL"})assert(listAsk(s,a)&&a.all&&a.details); // -a means the same with -l and without
  assert(listAsk("LS -L BLE",a)&&a.details&&a.named&&a.scope==ListScope::Ble);assert(listAsk("LS RADIO",a)&&a.scope==ListScope::Lora);
  for(const char* s:{"LS -","LS -Z","LS NOPE","LS ","LSX","LS 2","L"})assert(!listAsk(s,a));}
 assert(scopeMatch(ListScope::Lora,"LORA RX")&&!scopeMatch(ListScope::Lora,"C5 WIFI SCAN5")&&!scopeMatch(ListScope::Lora,"GPS STATUS"));assert(scopeMatch(ListScope::Gnss,"GPS STATUS")&&!scopeMatch(ListScope::Gnss,"LORA RX"));assert(advancedCommand("LORA TX"));
 NewPower np;OldPower op;assert(chargeCode(np,0)==1&&vbusMv(np,0)==5000&&chargeCode(op,0)==0&&vbusMv(op,0)==-1);assert(!strcmp(chargeText(0),"UNKNOWN")&&!strcmp(chargeText(3),"FULL"));char b[32];uptimeText(90061,b,sizeof b);assert(!strcmp(b,"1d 01h 01m 01s"));CpuWindow<uint32_t> w;w.sample(100,70,90);assert(w.percent[0]==-1);w.sample(200,140,180);assert(w.percent[0]==30&&w.percent[1]==10);w.sample(300,500,200);assert(w.percent[0]==-1&&w.percent[1]==80);w.reset();w.sample(0xfffffff0,0xfffffff0,0xfffffff0);w.sample(84,54,74);assert(w.percent[0]==30&&w.percent[1]==10);puts("PASS shared header compilation, scoped LS, charge capability, uptime, CPU counters and rollover");}
