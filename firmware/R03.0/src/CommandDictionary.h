#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdio.h>
namespace NH {
struct Command {const char* name; const char* alias; const char* detail;};
constexpr Command dictionary[]={
 {"LAB CONTRACT","LBC","Shared UI and CLI contract"},{"LAB STATUS","LBS","Current instrument / busy state"},{"SURVEY STATUS","SVS","Merged S3/C5 snapshot status"},{"SURVEY START","SVR","Guarded passive S3/C5 survey"},{"SURVEY CANCEL","SVC","Cancel merged survey"},{"SURVEY PAGE","SVP","Read completed snapshot page 1-4"},
 {"4CAST","4C","NEXUS forecast: 4cast --help / --zip 02129"},
 {"ALIAS","ALS","SET name command / DEL name / LIST"},{"FAULTS","FLT","RAM log; --flash saved records; --status destination"},{"SELFTEST","ST","Passive subsystem state"},{"MODE","M","List active modes; stable numeric IDs"},{"MODE STATUS","MS","Selected compatibility mode"},{"EXIT","QUIT","Return to logical idle"},{"FIELD STATUS","FS","Bounded field session and link recovery"},{"FIELD CANCEL","FC","Stop active or queued field session"},{"BUILD","B","Candidate identity"},{"HEALTH","HL","Instrument state and reset"},{"CHRONOS","CH","Monotonic clock and last C5 RTT"},{"NFC PROBE","NP","Grove and cap ACK probe"},{"NFC WRITE TEST","NWT","Write fixed text to empty formatted NTAG213"},{"NFC EMU TEST","NE","Original NDEF text profile 20s"},{"BLE SCAN","BS","Passive 5 second scan"},{"BLE STATUS","BT","Volatile BLE summary"},{"BLE CANCEL","BC","Stop scan"},{"LORA INIT","LI","Initialize cap"},{"LORA RX","LR","120s receive window"},{"LORA STATUS","LT","Radio status"},{"LORA STOP","LX","Stop radio"},{"LORA CONFIG","LC","kHz BW SF CR sync hex"},{"LORA PACKET","LP","Last received packet hex"},{"LORA TX","LTX","One armed bench hex packet"},{"LORA TEXT","LMSG","Send printable text, 1-56 bytes; raw radio"},{"GPS START","GS","10min GNSS acquisition"},{"GPS STATUS","GT","GGA/RMC/GSV fix / motion / age"},{"GPS STOP","GX","Stop probe"},{"CONNECT","C","Resume saved S3 Wi-Fi; physical R after brownout"},{"STATUS","S","Local terminal status"},{"VERSION","V","Firmware identity"},{"UPTIME","UP","Seconds since boot"},{"MEMORY","MEM","Internal heap and stack"},{"PING","P","Local responsiveness"},{"SYSTEM","SYS","Chip and partition details"},{"INFO","I","Same as SYSTEM"},{"POWER","PWR","Battery estimate / uptime / CPU / charge / ADC guard"},{"NETINFO","NET","Network availability"},{"CAPS","CAP","Supported instruments"},{"NFC INFO","N","Reader information"},{"NFC SCAN","NS","Start read-only tag scan"},{"NFC STATUS","NR","Tag scan result"},{"NFC NDEF","ND","Read decoded NDEF result"},{"NFC CANCEL","NC","Close reader session"},{"BUS INFO","BUS","Grove pin mapping"},{"DISPLAY STATUS","DS","Artwork and display timing"},{"HEX","HX","Decimal to hexadecimal"},{"DEC","DC","Hexadecimal to decimal"},{"HELP","H","Quick command guide"},{"DICT","D","Search D NFC 2; --browse opens the page, CLI lists"},{"ALIASES","A","List command shortcuts"},{"CLEAR","CLS","Clear local terminal screen/history"},{"WEB STATUS","WEB","HTTP availability"},{"C5 INFO","C5","Direct C5 connection state"},{"C5 RESULT","WR","Last framed diagnostic"},{"C5 CANCEL","WC","Cancel pending request"},{"C5 PING","WP","Start direct diagnostic"},{"C5 STATUS","WS","Start C5 status request"},{"C5 MEMORY","WM","Start C5 heap request"},{"C5 REMOTE INFO","WI","Remote chip info"},{"C5 VERSION","WV","Remote firmware"},{"C5 NETINFO","WN","Remote network"},{"C5 CHANNEL","WCH","Remote channel"},{"C5 UPTIME","WU","Remote uptime"},{"C5 COMMANDS","WLS","Remote command inventory (v6.7)"},{"C5 WIFI HELP","WWH","Remote Wi-Fi help"},{"C5 WIFI SCAN24","W24","2.4 GHz AP discovery"},{"C5 WIFI SCAN5","W5","5 GHz AP discovery"},{"C5 CAPS","WCP","Remote capability list"},{"C5 TIME","WT","Remote time"},{"C5 BRIDGE STATUS","WB","Remote bridge status"},{"MARKET STATUS","MKT","Desktop market guidance"},{"TAPE","TP","Desktop ticker guidance"},{"LAB EVIDENCE STATUS","LES","Read volatile edge journal status"},{"LAB EVIDENCE SNAPSHOT","LEF","Freeze metadata-only journal copy"},{"LAB EVIDENCE PAGE","LEP","Read frozen journal page 1-8"},{"C5 PEER","CPR","Observed bridge identity and freshness"},
 {"ZT","","Zigbee/Thread card summary + help"},{"ZT STATUS","ZTS","NH-MESH view; queues C5 refresh"},{"ZT KEY STATUS","","Zigbee/Thread key fingerprint only"},{"ZT KEY CLEAR","","Erase Cardputer Zigbee/Thread key"},{"ZT DO","","Signed op, e.g. ZT DO ZB PERMIT 60"}
};
// One immutable alias registry. Normalize ASCII commands before dispatch on every surface.
inline bool normalize(const char* raw,char* out,size_t cap){
 if(!cap)return false;
 size_t n=0;bool space=true;
 for(;*raw;++raw){unsigned char c=*raw;if(c==' '||c=='\t'){if(!space){if(n+1>=cap)return false;out[n++]=' ';}space=true;}else{if(c<32||c>126||n+1>=cap)return false;out[n++]=(c>='a'&&c<='z')?char(c-32):char(c);space=false;}}
 if(n&&out[n-1]==' ')--n;
 out[n]=0;return true;
}
inline bool takesArgs(const char* name){return !strcmp(name,"LAB EVIDENCE PAGE")||!strcmp(name,"SURVEY PAGE")||!strcmp(name,"4CAST")|| !strcmp(name,"MODE")||!strcmp(name,"DICT")||!strcmp(name,"FAULTS")||!strcmp(name,"HEX")||!strcmp(name,"DEC")||!strcmp(name,"LORA CONFIG")||!strcmp(name,"LORA TX")||!strcmp(name,"LORA TEXT")||!strcmp(name,"C5 RESULT")||!strcmp(name,"ZT DO");}
inline bool expand(char* cmd,size_t size){
 char normalized[128]{};if(!normalize(cmd,normalized,sizeof normalized))return false;
 const char* name=normalized;const char* tail="";
 if(!strcmp(normalized,"?")||!strcmp(normalized,"--HELP")||!strcmp(normalized,"-H"))name="HELP";
 else if(!strcmp(normalized,"MODE --STATUS"))name="MODE STATUS";
 else if(!strcmp(normalized,"C5 --HELP")||!strcmp(normalized,"C5 -H")){name="DICT";tail=" C5";}
 else if(!strcmp(normalized,"C5 --PEER"))name="C5 PEER";
 else if(!strcmp(normalized,"C5 --INFO"))name="C5 INFO";
 else if(!strcmp(normalized,"C5 --STATUS"))name="C5 STATUS";
 else if(!strcmp(normalized,"FAULTS --HELP")||!strcmp(normalized,"FLT --HELP")){name="DICT";tail=" FAULTS";}
 else if(!strcmp(normalized,"DICT --BROWSE")||!strcmp(normalized,"D --BROWSE"))name="DICT";
 else if(!strcmp(normalized,"LS"))name="DICT";
 else if(!strcmp(normalized,"MAN")||!strncmp(normalized,"MAN ",4)){name="DICT";tail=normalized+3;}
 else if(!strcmp(normalized,"WEXP"))name="C5 INFO";
 else if(!strncmp(normalized,"WEXP ",5)){
  const char* sub=normalized+5;
  if(!strcmp(sub,"C")||!strcmp(sub,"CONNECT"))name="CONNECT";
  else if(!strcmp(sub,"I")||!strcmp(sub,"INFO"))name="C5 REMOTE INFO";
  else if(!strcmp(sub,"S"))name="C5 STATUS";
  else if(!strcmp(sub,"V"))name="C5 VERSION";
  else if(!strcmp(sub,"P"))name="C5 PING";
  else if(!strcmp(sub,"D")||!strcmp(sub,"DICT")||!strcmp(sub,"HELP")){name="DICT";tail=" C5";}
  else{name="C5";tail=normalized+4;}
 }else for(const auto& c:dictionary){size_t len=strlen(c.alias);if(!len)continue;if(!strcmp(normalized,c.alias)||(takesArgs(c.name)&&!strncmp(normalized,c.alias,len)&&normalized[len]==' ')){name=c.name;tail=normalized+len;break;}}
 int n=snprintf(cmd,size,"%s%s",name,tail);return n>=0&&size_t(n)<size;
}
inline bool dictionaryQuery(const char* arg,char* term,size_t cap,unsigned& page){
 page=1;if(!cap||strlen(arg)>=cap)return false;snprintf(term,cap,"%s",arg);
 char* last=strrchr(term,' ');char* digits=last?last+1:term;
 if(*digits){unsigned value=0;bool all=true;for(const char* p=digits;*p;++p){if(*p<'0'||*p>'9'){all=false;break;}if(value>999)return false;value=value*10+unsigned(*p-'0');}if(all){if(!value||value>999)return false;page=value;if(last)*last=0;else term[0]=0;}}
 return true;
}
inline bool dictionaryMatch(const Command& e,const char* term){return !*term||strstr(e.name,term)||(*e.alias&&strstr(e.alias,term));}
// Fixed, bounded user registry, persisted separately by application.
struct UserAliases {
 static constexpr unsigned CAP=32; struct Entry {char name[12];char target[64];};
 Entry entries[CAP]{};
 static bool reserved(const char* n){if(!strcmp(n,"?")||!strcmp(n,"LS")||!strcmp(n,"MAN")||!strcmp(n,"WEXP")||!strcmp(n,"MENU")||!strcmp(n,"LOCAL")||!strcmp(n,"HOST")||!strcmp(n,"COMMANDS")||!strcmp(n,"SCAN")||!strcmp(n,"STOP")||!strcmp(n,"INIT")||!strcmp(n,"RX")||!strcmp(n,"RESULT")||!strcmp(n,"CANCEL")||!strcmp(n,"CHANNEL")||!strcmp(n,"TIME"))return true;for(const auto& e:dictionary)if(!strcmp(n,e.name)||!strcmp(n,e.alias)||(!strncmp(e.name,n,strlen(n))&&e.name[strlen(n)]==' '))return true;return false;}
 static bool goodName(const char* n){size_t l=strlen(n);if(!l||l>=sizeof(Entry::name)||reserved(n))return false;for(;*n;++n)if(!((*n>='A'&&*n<='Z')||(*n>='0'&&*n<='9')||*n=='_'))return false;return true;}
 static bool goodTarget(const char* t){if(!*t||strlen(t)>=sizeof(Entry::target))return false;for(const auto& e:dictionary){if(!strcmp(e.name,"ALIAS"))continue;size_t l=strlen(e.name);if(!strcmp(t,e.name)||(takesArgs(e.name)&&!strncmp(t,e.name,l)&&t[l]==' '))return true;}return false;}
 bool valid()const{for(unsigned i=0;i<CAP;++i){auto& e=entries[i];if(!memchr(e.name,0,sizeof e.name)||!memchr(e.target,0,sizeof e.target))return false;if(!*e.name){if(*e.target)return false;continue;}if(!goodName(e.name)||!goodTarget(e.target))return false;for(unsigned j=0;j<i;++j)if(!strcmp(e.name,entries[j].name))return false;}return true;}
 bool set(const char* name,const char* target){if(!goodName(name)||!goodTarget(target))return false;int slot=-1;for(unsigned i=0;i<CAP;++i){if(!strcmp(entries[i].name,name)){slot=i;break;}if(slot<0&&!*entries[i].name)slot=i;}if(slot<0)return false;auto& e=entries[slot];e={};snprintf(e.name,sizeof e.name,"%s",name);snprintf(e.target,sizeof e.target,"%s",target);return true;}
 bool del(const char* name){for(auto& e:entries)if(*e.name&&!strcmp(name,e.name)){e={};return true;}return false;}
 bool resolve(char* cmd,size_t cap)const{for(const auto& e:entries)if(*e.name&&!strcmp(cmd,e.name)){if(strlen(e.target)>=cap)return false;snprintf(cmd,cap,"%s",e.target);break;}return true;}
};
}
