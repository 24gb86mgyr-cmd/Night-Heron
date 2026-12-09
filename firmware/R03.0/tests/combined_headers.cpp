#include <cassert>
#include <cstdio>
#include "../src/SurveyRows.h"
#include "../src/RadioPolicy.h"
#include "../src/ScopedList.h"
#include "../src/PowerReadings.h"
#include "../src/GnssFix.h"
struct NewPower{int getChargeState(){return 1;}int getVBUSVoltage(){return 5000;}};struct OldPower{};
int main(){using namespace NH;
 assert(surveyHexDigit('a')==10&&hexDigit('A')==10);
 assert(listKind("LS -AL")==ListKind::AllLong&&listKind("LS -U")==ListKind::Universal&&listKind("LS -UL")==ListKind::UniversalLong&&listKind("LS -L")==ListKind::Long);assert(scopeMatch(ListScope::Lora,"LORA RX")&&!scopeMatch(ListScope::Lora,"C5 WIFI SCAN5")&&!scopeMatch(ListScope::Lora,"GPS STATUS"));assert(scopeMatch(ListScope::Gnss,"GPS STATUS")&&!scopeMatch(ListScope::Gnss,"LORA RX"));assert(advancedCommand("LORA TX"));
 NewPower np;OldPower op;assert(chargeCode(np,0)==1&&vbusMv(np,0)==5000&&chargeCode(op,0)==0&&vbusMv(op,0)==-1);assert(!strcmp(chargeText(0),"UNKNOWN")&&!strcmp(chargeText(3),"FULL"));char b[32];uptimeText(90061,b,sizeof b);assert(!strcmp(b,"1d 01h 01m 01s"));CpuWindow<uint32_t> w;w.sample(100,70,90);assert(w.percent[0]==-1);w.sample(200,140,180);assert(w.percent[0]==30&&w.percent[1]==10);w.sample(300,500,200);assert(w.percent[0]==-1&&w.percent[1]==80);w.reset();w.sample(0xfffffff0,0xfffffff0,0xfffffff0);w.sample(84,54,74);assert(w.percent[0]==30&&w.percent[1]==10);puts("PASS shared header compilation, scoped LS, charge capability, uptime, CPU counters and rollover");}
