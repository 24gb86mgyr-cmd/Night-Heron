#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdio.h>
namespace NH {
struct Command {const char* name; const char* alias; const char* detail;};
// The detail reads as a how-to: what it does, and where it helps, how to run it and what you will see.
// DICT prints the command reference in the terminal.
constexpr Command dictionary[]={
 {"LAB CONTRACT","LBC","The agreed list of screens and commands this firmware and the desktop Lab share. Use it to check the Lab is speaking the same version."},
 {"LAB STATUS","LBS","What the device is doing for the Lab right now: which instrument is busy, what is idle."},
 {"SURVEY STATUS","SVS","A merged view of the last Wi-Fi survey from this board and the C5: how many networks, and whether a scan is still running."},
 {"SURVEY START","SVR","Starts a passive Wi-Fi survey across this board and the C5. It listens only and never connects. Watch SURVEY STATUS for the count."},
 {"SURVEY CANCEL","SVC","Stops a survey that is running."},
 {"SURVEY PAGE","SVP","Reads one page (1-4) of the finished survey, once it has stopped."},
 {"4CAST","4C","Weather from NEXUS. Bare 4CAST uses ZIP 02129; add a five-digit US ZIP for anywhere else."},
 {"SCAN","SC","Looks around with whatever the mode you are in hears: Wi-Fi here, or add BLE, NFC, 24 or 5 to aim it."},
 {"STOP","X","Stops whatever instrument is running right now."},
 {"ALIAS","ALS","Alias for DICT. Use ALIAS LIST, ALIAS SET or ALIAS DEL to manage your shortcuts."},
 {"FAULTS","FLT","The faults the device has logged recently: brownouts, driver errors, resets."},
 {"SELFTEST","ST","Checks each subsystem without starting it, and reports what is ready."},
 {"MODE","M","Lists the compatibility modes and their numbers. M 26 is the C5 bridge."},
 {"MODE STATUS","MS","Which mode is selected now."},
 {"EXIT","QUIT","Leaves the current mode, back to the plain Terminal."},
 {"FIELD STATUS","FS","Whether a bounded field session (radio, NFC, GNSS, BLE) is active, and how Wi-Fi recovers once it ends."},
 {"FIELD CANCEL","FC","Stops an active or queued field session and frees the radios."},
 {"BUILD","B","The exact build this firmware was made from."},
 {"HEALTH","HL","Each instrument's state, with a way to reset the health counters."},
 {"CHRONOS","CH","The device clock since boot, and the last round-trip time to the C5."},
 {"NFC PROBE","NP","Checks the NFC reader answers on the Grove and cap buses without starting a session. Use it first when a tag read keeps failing."},
 {"NFC WRITE TEST","NWT","Writes the fixed text 'Night Heron lab' to a blank, formatted NTAG213. It refuses any tag that already holds data. Present one blank tag."},
 {"NFC EMU TEST","NE","Makes this board act as a small read-only NDEF text tag for 20 seconds, so you can test a reader. It answers reads only."},
 {"BLE SCAN","BS","Listens for nearby Bluetooth LE devices for about five seconds, then lists them strongest first. Passive; it never connects."},
 {"BLE STATUS","BT","The devices from the last BLE scan, strongest first."},
 {"BLE CANCEL","BC","Stops a BLE scan early."},
 {"LORA INIT","LI","Brings the LoRa radio up on the current profile. Do this before RX if the radio is cold."},
 {"LORA RX","LR","Opens a receive window and shows each packet with its signal. On the RADIO card, left/right picks RX, GNSS, PROFILE or TEXT."},
 {"LORA STATUS","LT","The radio's state: profile, packet counts, last error, and whether TX is armed."},
 {"LORA STOP","LX","Stops the radio and disarms TX."},
 {"LORA CONFIG","LC","Sets the radio profile: kHz BW SF CR sync-hex. It takes effect on the next INIT or RX."},
 {"LORA PACKET","LP","The last packet received this session, in hex and text."},
 {"LORA TX","LTX","Sends one hex packet, bench only. Needs a valid TX profile and a physical arm (ENTER on the TEXT card), then the Y key. Dummy load only."},
 {"LORA TEXT","LMSG","Sends up to 56 printable characters over the raw radio. Write it on the TEXT card, ENTER to review and arm, then press Y. Bench, dummy load only."},
 {"GPS START","GS","Starts GNSS and tries for a fix for up to ten minutes. It needs a view of the sky. Watch the GNSS card for satellites and position."},
 {"GPS STATUS","GT","The current fix: satellites, position, age and motion."},
 {"GPS STOP","GX","Stops the GNSS receiver."},
 {"CONNECT","C","Joins the Wi-Fi network you saved. After a brownout, press the physical R to resume."},
 {"STATUS","S","How things stand in the mode you are in."},
 {"VERSION","V","Which firmware is running."},
 {"UPTIME","UP","Seconds since the last boot."},
 {"MEMORY","MEM","Free heap and stack headroom."},
 {"PING","P","A quick check that the Terminal is answering."},
 {"SYSTEM","SYS","Chip, flash and partition details."},
 {"INFO","I","Same as SYSTEM: chip, memory and storage."},
 {"POWER","PWR","Battery estimate, uptime, CPU, charge state and the voltage guard."},
 {"NETINFO","NET","Whether Wi-Fi is up, and the address it has."},
 {"CAPS","CAP","Which instruments this build supports."},
 {"NFC INFO","N","About the NFC reader: the chip, and what READ, WRITE TEST and EMU TEST each do."},
 {"NFC SCAN","NS","Reads one tag, read-only. Present a single tag within five seconds; it shows the UID, type, capacity and any NDEF."},
 {"NFC STATUS","NR","The result of the last tag read."},
 {"NFC NDEF","ND","The decoded NDEF records from the last read."},
 {"NFC CANCEL","NC","Closes the reader session and clears any RF warning."},
 {"BUS INFO","BUS","Which Grove pins carry the I2C bus."},
 {"DISPLAY STATUS","DS","Boot-art and idle timing, brightness, and the panel geometry."},
 {"HEX","HX","Converts a decimal number to hexadecimal."},
 {"DEC","DC","Converts a hex number to decimal."},
 {"HELP","H","The plain-English basics. H and a word (H GPS) finds the commands about it."},
 {"DICT","D","Searches the dictionary. D and a word lists every command about it; add a page number for more."},
 {"ALIASES","A","Your shortcuts first, then every built-in short form."},
 {"CLEAR","CLS","Empties the Terminal screen and its history."},
 {"WEB STATUS","WEB","Whether the on-device web console is reachable."},
 {"C5 INFO","C5","The direct connection state to the C5 bridge."},
 {"C5 RESULT","WR","The last framed answer the C5 returned."},
 {"C5 CANCEL","WC","Cancels a C5 request that is still pending."},
 {"C5 PING","WP","Starts a direct round-trip check to the C5."},
 {"C5 STATUS","WS","Asks the C5 for its status."},
 {"C5 MEMORY","WM","Asks the C5 for its free heap."},
 {"C5 REMOTE INFO","WI","The C5's own chip details."},
 {"C5 VERSION","WV","The firmware the C5 is running."},
 {"C5 NETINFO","WN","The C5's network state."},
 {"C5 CHANNEL","WCH","The radio channel the C5 is on."},
 {"C5 UPTIME","WU","How long the C5 has been up."},
 {"C5 COMMANDS","WLS","The commands the connected C5 image offers (v6.7)."},
 {"C5 WIFI HELP","WWH","The C5's own Wi-Fi help."},
 {"C5 WIFI SCAN24","W24","Asks the C5 to find 2.4 GHz access points."},
 {"C5 WIFI SCAN5","W5","Asks the C5 to find 5 GHz access points, which this board cannot hear on its own."},
 {"C5 CAPS","WCP","What the connected C5 image can do."},
 {"C5 TIME","WT","The C5's clock."},
 {"C5 BRIDGE STATUS","WB","The health of the C5 bridge link."},
 {"MARKET STATUS","MKT","Market data lives in the desktop Lab; the S3 has no provider."},
 {"TAPE","TP","The ticker lives in the desktop Lab."},
 {"LAB EVIDENCE STATUS","LES","The live edge journal: how many samples it holds, how many pages, and any drops."},
 {"LAB EVIDENCE SNAPSHOT","LEF","Freezes a metadata-only copy of the journal so it can be read out."},
 {"LAB EVIDENCE PAGE","LEP","Reads one frozen journal page (1-8)."},
 {"C5 PEER","CPR","The bridge identity the device has observed, and how fresh it is."},
 {"ZT","","A summary of the Zigbee/Thread card, with its own help."},
 {"ZT STATUS","ZTS","The local NH-MESH view; queues a refresh from the C5."},
 {"ZT KEY STATUS","","The Zigbee/Thread key fingerprint only, never the key itself."},
 {"ZT KEY CLEAR","","Erases the Cardputer's Zigbee/Thread key."},
 {"ZT DO","","Signs and sends one mesh operation, e.g. ZT DO ZB PERMIT 60."}
};
// One immutable alias registry. Normalize ASCII commands before dispatch on every surface.
inline bool normalize(const char* raw,char* out,size_t cap){
 if(!cap)return false;
 size_t n=0;bool space=true;
 for(;*raw;++raw){unsigned char c=*raw;if(c==' '||c=='\t'){if(!space){if(n+1>=cap)return false;out[n++]=' ';}space=true;}else{if(c<32||c>126||n+1>=cap)return false;out[n++]=(c>='a'&&c<='z')?char(c-32):char(c);space=false;}}
 if(n&&out[n-1]==' ')--n;
 out[n]=0;return true;
}
inline bool takesArgs(const char* name){return !strcmp(name,"LAB EVIDENCE PAGE")||!strcmp(name,"SURVEY PAGE")||!strcmp(name,"4CAST")|| !strcmp(name,"MODE")||!strcmp(name,"DICT")||!strcmp(name,"HEX")||!strcmp(name,"DEC")||!strcmp(name,"LORA CONFIG")||!strcmp(name,"LORA TX")||!strcmp(name,"LORA TEXT")||!strcmp(name,"C5 RESULT")||!strcmp(name,"ZT DO");}
inline bool expand(char* cmd,size_t size){
 char normalized[128]{};if(!normalize(cmd,normalized,sizeof normalized))return false;
 const char* name=normalized;const char* tail="";
 if(!strcmp(normalized,"?"))name="HELP";
 // WIFI/BLE/LORA were here as shared MODE 14/13/24 aliases through V5, but that
 // made them reachable from USB dispatch, not just the local Terminal they were
 // meant for (independent V5 review, finding #4). They're now rewritten earlier,
 // local-input-only, in main.cpp's pre-dispatch() shortcut block instead.
 // "C5" is intentionally NOT added here: it is already the existing alias for
 // C5 INFO (direct connection state). Redirecting it to MODE 26 would silently
 // break that working command. Spec asked for c5->mode 26; left as an open
 // naming conflict to raise rather than resolve unilaterally -- see report.
 else if(!strcmp(normalized,"ALIAS")||!strcmp(normalized,"ALS"))name="DICT";
 else if(!strncmp(normalized,"ALIAS ",6)&&strncmp(normalized,"ALIAS LIST",10)&&strncmp(normalized,"ALIAS SET",9)&&strncmp(normalized,"ALIAS DEL",9)){name="DICT";tail=normalized+5;}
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
 // A name that has since become a built-in word loses only its own entry, not the whole table.
 void repair(){for(unsigned i=0;i<CAP;++i){auto& e=entries[i];bool ok=memchr(e.name,0,sizeof e.name)&&memchr(e.target,0,sizeof e.target)&&*e.name&&goodName(e.name)&&goodTarget(e.target);for(unsigned j=0;ok&&j<i;++j)if(!strcmp(e.name,entries[j].name))ok=false;if(!ok)e={};}}
 bool set(const char* name,const char* target){if(!goodName(name)||!goodTarget(target))return false;int slot=-1;for(unsigned i=0;i<CAP;++i){if(!strcmp(entries[i].name,name)){slot=i;break;}if(slot<0&&!*entries[i].name)slot=i;}if(slot<0)return false;auto& e=entries[slot];e={};snprintf(e.name,sizeof e.name,"%s",name);snprintf(e.target,sizeof e.target,"%s",target);return true;}
 bool del(const char* name){for(auto& e:entries)if(*e.name&&!strcmp(name,e.name)){e={};return true;}return false;}
 bool resolve(char* cmd,size_t cap)const{for(const auto& e:entries)if(*e.name&&!strcmp(cmd,e.name)){if(strlen(e.target)>=cap)return false;snprintf(cmd,cap,"%s",e.target);break;}return true;}
};
}

