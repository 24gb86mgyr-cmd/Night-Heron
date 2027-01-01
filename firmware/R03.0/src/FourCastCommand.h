#pragma once
#include "FourCast2.h"

namespace NHWeather {
// Parses canonical 4CAST commands after the existing terminal normalizer.
enum class Action { Invalid, Request, Host, Units, Status, Cancel, Result, Hourly, Week, Alerts, Help };
struct Command {
 Action action=Action::Invalid;
 char zip[6]{}, host[16]{}, units=0;
};
inline Command parseCommand(const char* cmd) {
 Command result;
 if (!cmd) return result;
 const char* p=cmd;
 if (!strcmp(p,"4CAST")) {result.action=Action::Request;return result;}
 if (strncmp(p,"4CAST ",6)) return result;
 p+=6;
 // GNU-style action flags share the legacy parser and its validation.
 if(!strcmp(p,"-H"))p="HELP";
 else if(!strncmp(p,"--",2)){
  p+=2;
  if(!*p||*p==' '||(*p>='0'&&*p<='9'))return result;
 }
 if (!strcmp(p,"REFRESH")) result.action=Action::Request;
 else if (!strcmp(p,"STATUS")) result.action=Action::Status;
 else if (!strcmp(p,"CANCEL")) result.action=Action::Cancel;
 else if (!strcmp(p,"RESULT")||!strcmp(p,"NOW")||!strcmp(p,"NEAR")) result.action=Action::Result;
 else if (!strcmp(p,"HOURLY")) result.action=Action::Hourly;
 else if (!strcmp(p,"WEEK")) result.action=Action::Week;
 else if (!strcmp(p,"ALERTS")) result.action=Action::Alerts;
 else if (!strcmp(p,"HELP")) result.action=Action::Help;
 else if (!strncmp(p,"HOST ",5) && p[5] && copy(result.host,p+5)) result.action=Action::Host;
 else if (!strcmp(p,"UNITS C")||!strcmp(p,"UNITS F")) {result.action=Action::Units;result.units=p[6];}
 else {
  if (!strncmp(p,"ZIP ",4)) p+=4;
  const size_t n=strlen(p);
  if (n!=5 && n!=7) return result;
  memcpy(result.zip,p,5);
  if (!zipValid(result.zip) || (n==7 && (p[5]!=' ' || (p[6]!='C'&&p[6]!='F')))) return Command{};
  result.units=n==7?p[6]:0;
  result.action=Action::Request;
 }
 return result;
}
}
