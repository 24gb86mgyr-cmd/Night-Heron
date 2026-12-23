#pragma once
#include "CommandDictionary.h"
#include "ScopedList.h"
// The words that mean the same thing everywhere: every Terminal mode, and USB. c = connect, s = status,
// x = stop, ls = list. They come before any longer name, and the DICTIONARY card opens on them.
namespace NH {
struct Basic{const char* key;const char* what;const char* use;const char* detail;}; // use: what ENTER types in the Terminal
constexpr Basic basics[]={
 {"C","CONNECT WI-FI","C","Joins the Wi-Fi network you saved. Same in every mode."},
 {"S","STATUS","S","How things are in the mode you are in."},
 {"SCAN","LOOK AROUND","SCAN","Wi-Fi, or what your mode hears. Also SCAN BLE, NFC, 24, 5."},
 {"X","STOP","X","Stops whatever is running."},
 {"LS","LIST COMMANDS","LS","Commands of the mode you are in. LS BLE lists that module."},
 {"LS -L","WITH DETAILS","LS -L","The same list, and what each command does."},
 {"LS -A","LIST THEM ALL","LS -A","Every command there is. LS -AL adds what each one does."},
 {"D GPS","FIND A COMMAND","D ","D and a word finds every command about it."},
 {"CD BLE","OPEN A CARD","CD ","CD and a name opens that card on this device."},
 {"CD ..","GO HOME","CD ..","Back to the home screen."},
 {"G=...","MAKE YOUR OWN","","Type G=GPS START and G does that. UNALIAS G removes it."},
 {"A","ALL SHORTCUTS","A","Yours first, then every built-in short form."},
 {"P","PING","P","Is it answering?"},
 {"V","VERSION","V","Which firmware is running."},
 {"I","CHIP INFO","I","Chip, memory and storage."},
 {"M","CHANGE MODE","M","Lists the modes. M 26 is the C5 bridge."},
 {"Q","LEAVE MODE","Q","Back to the plain Terminal."},
 {"CLS","CLEAR SCREEN","CLS","Empties the Terminal screen and its history."},
 {"H","THIS LIST","H","These basics. H GPS works like D GPS."},
};
constexpr unsigned BASICS=sizeof basics/sizeof basics[0];
// Other words people type for the same thing. One of your own shortcuts with that name wins.
struct Word{const char* word;const char* means;};
constexpr Word words[]={
 {"Q","EXIT"},{"L","LS"},{"LL","LS -L"},{"LA","LS -A"},{"DIR","LS"},{"FIND","DICT"},{"JOIN","CONNECT"},{"STAT","STATUS"},{"KILL","STOP"},{"END","STOP"},
 {"VER","VERSION"},{"UNAME","VERSION"},{"BAT","POWER"},{"BATT","POWER"},{"BATTERY","POWER"},{"IP","NETINFO"},{"IFCONFIG","NETINFO"},{"FREE","MEMORY"},{"DMESG","FAULTS"},{"LOG","FAULTS"},
};
inline bool isWord(const char* s,size_t n){if(!n||n>11)return false;for(size_t i=0;i<n;++i){if(!((s[i]>='A'&&s[i]<='Z')||(s[i]>='0'&&s[i]<='9')||s[i]=='_'))return false;}return true;}
// Rewrites a normalized command into the dictionary's own words. False if the result would not fit.
inline bool simplify(char* cmd,size_t cap,const UserAliases& mine){
 char out[160];int n=-1;auto done=[&]{if(n<0)return true;if(size_t(n)>=cap||size_t(n)>=sizeof out)return false;memcpy(cmd,out,size_t(n)+1);return true;};
 // name=command, name = command, alias name=command, unalias name
 if(!strncmp(cmd,"UNALIAS ",8)){n=snprintf(out,sizeof out,"ALIAS DEL %s",cmd+8);return done();}
 if(const char* eq=strchr(cmd,'=')){
  const char* a=!strncmp(cmd,"ALIAS SET ",10)?cmd+10:!strncmp(cmd,"ALIAS ",6)?cmd+6:cmd;size_t len=size_t(eq-a);while(len&&a[len-1]==' ')--len;const char* b=eq+1;while(*b==' ')++b;
  if(eq>a&&isWord(a,len)&&*b){n=snprintf(out,sizeof out,"ALIAS SET %.*s %s",int(len),a,b);return done();}
 }
 size_t len=strcspn(cmd," ");const char* tail=cmd+len;char first[12]{};if(len>=sizeof first)return true;memcpy(first,cmd,len);
 if(!*tail){for(const auto& e:mine.entries)if(*e.name&&!strcmp(e.name,first))return true;}
 if(*tail&&(!strcmp(first,"H")||!strcmp(first,"HELP")||!strcmp(first,"?"))){n=snprintf(out,sizeof out,"DICT%s",tail);return done();}
 if(*tail&&!strcmp(first,"SCAN")){
  static constexpr Word at[]={{"WIFI","SURVEY START"},{"BLE","BLE SCAN"},{"BT","BLE SCAN"},{"NFC","NFC SCAN"},{"LORA","LORA RX"},{"RADIO","LORA RX"},{"24","C5 WIFI SCAN24"},{"2.4","C5 WIFI SCAN24"},{"5","C5 WIFI SCAN5"}};
  for(const auto& w:at)if(!strcmp(tail+1,w.word)){n=snprintf(out,sizeof out,"%s",w.means);return done();}
 }
 for(const auto& w:words){
  if(!strcmp(first,w.word)){n=snprintf(out,sizeof out,"%s%s",w.means,tail);return done();}
 }
 return true;
}
// LS, its flags and a module name, in any order: LS -L BLE, LS RADIO, LS -A.
struct ListAsk{bool all=false,details=false,named=false;ListScope scope=ListScope::Local;};
inline bool listAsk(const char* s,ListAsk& ask){
 if(strncmp(s,"LS",2)||(s[2]&&s[2]!=' '))return false;
 ask=ListAsk{};s+=2;
 static constexpr struct{const char* word;ListScope scope;} at[]={{"WIFI",ListScope::Wifi},{"NET",ListScope::Wifi},{"NETWORK",ListScope::Wifi},{"C5",ListScope::Wexp},{"WEXP",ListScope::Wexp},{"BRIDGE",ListScope::Wexp},{"LORA",ListScope::Lora},{"RADIO",ListScope::Lora},{"GPS",ListScope::Gnss},{"GNSS",ListScope::Gnss},{"BLE",ListScope::Ble},{"BT",ListScope::Ble},{"NFC",ListScope::Nfc},{"BUS",ListScope::Bus},{"I2C",ListScope::Bus},{"POWER",ListScope::Power},{"SYSTEM",ListScope::System},{"SYS",ListScope::System},{"WEB",ListScope::Console},{"LAB",ListScope::Console}};
 while(*s==' '){
  ++s;const size_t n=strcspn(s," ");if(!n)return false;
  if(*s=='-'){if(n<2)return false;for(size_t i=1;i<n;++i)if(s[i]=='A'||s[i]=='U')ask.all=true;else if(s[i]=='L')ask.details=true;else return false;}
  else{bool ok=false;for(const auto& w:at)if(strlen(w.word)==n&&!strncmp(w.word,s,n)){ask.scope=w.scope;ask.named=ok=true;}if(!ok)return false;}
  s+=n;
 }
 return !*s;
}
}
