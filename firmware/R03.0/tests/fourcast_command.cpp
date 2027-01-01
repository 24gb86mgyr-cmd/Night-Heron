#include "../src/FourCastCommand.h"
#include "../src/CommandDictionary.h"
#include <cassert>
#include <cstring>
#include <cstdio>
#include <initializer_list>
int main(){
 using namespace NHWeather;
 auto a=parseCommand("4CAST 02129 C");
 assert(a.action==Action::Request && !strcmp(a.zip,"02129") && a.units=='C');
 assert(parseCommand("4CAST").action==Action::Request);
 assert(parseCommand("4CAST STATUS").action==Action::Status);
 assert(parseCommand("4CAST CANCEL").action==Action::Cancel);
 assert(parseCommand("4CAST RESULT").action==Action::Result);
 assert(parseCommand("4CAST HOURLY").action==Action::Hourly);
 assert(parseCommand("4CAST WEEK").action==Action::Week);
 assert(parseCommand("4CAST ALERTS").action==Action::Alerts);
 assert(parseCommand("4CAST HELP").action==Action::Help);
 assert(parseCommand("4CAST --HELP").action==Action::Help);
 assert(parseCommand("4CAST --ZIP 02129 C").units=='C');
 assert(parseCommand("4CAST --UNITS F").units=='F');
 assert(parseCommand("4CAST --STATUS").action==Action::Status);
 assert(parseCommand("4CAST --BOGUS").action==Action::Invalid);
 assert(parseCommand("4CAST UNITS F").units=='F');
 assert(!strcmp(parseCommand("4CAST HOST 192.168.1.2").host,"192.168.1.2"));
 for(const char* invalid:{"4CAST 1234","4CAST 123456","4CAST 02129 K","4CAST 02129 CF","4CAST HOST ","4CAST HOST 1234567890123456","4CAST STATUS X","4CASTER","4CAST GPS"}) assert(parseCommand(invalid).action==Action::Invalid);
 char normalized[128]="4c 02129 f";assert(NH::expand(normalized,sizeof normalized));
 a=parseCommand(normalized);assert(a.action==Action::Request&&a.units=='F'&&!strcmp(a.zip,"02129"));
 strcpy(normalized,"4cast --zip 02129");assert(NH::expand(normalized,sizeof normalized));
 a=parseCommand(normalized);assert(a.action==Action::Request&&!strcmp(a.zip,"02129")&&a.units==0);
 strcpy(normalized,"4cast --help");assert(NH::expand(normalized,sizeof normalized));
 assert(parseCommand(normalized).action==Action::Help);
 puts("PASS 4CAST command request, aliases, status, cancellation, cached views and malformed input");
}
