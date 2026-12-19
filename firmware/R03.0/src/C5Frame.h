#pragma once
#include <cstdio>
#include <cstring>
#include <cstdint>
#include "FourCast.h"
#include "MeshProtocol.h"
namespace NH {
// ZB STATUS / ZB SCAN: v6.9 experimental Zigbee/Thread diagnostics, present
// only on a C5 build with NH_ZIGBEE_EXPERIMENTAL defined (see
// BitPirateC5WirelessExpander docs/EXPERIMENTAL-v6.9-ZIGBEE-THREAD.md). On a
// bridge without that build, these still route through the normal @C5
// BEGIN/END frame and simply return whatever text the C5 firmware gives for
// an unrecognized command -- allowlisting here does not claim the bridge
// supports them, only that the S3 is willing to forward and frame them.
inline bool allowedC5(const char* c){if(!c)return false;if(!strncmp(c,"MESH ",5))return Mesh::commandAllowed(c);if(!strncmp(c,"4CAST ",6))return validWeatherZip(c+6);const char* a[]={"PING","INFO","STATUS","NETINFO","VERSION","UPTIME","MEMORY","CHANNEL","CAPS","TIME","BRIDGE STATUS","COMMANDS","WIFI HELP","WIFI SCAN24","WIFI SCAN5","ZB STATUS","ZB SCAN"};for(auto s:a)if(!strcmp(c,s))return true;return false;}
struct C5Frame {
 static constexpr unsigned LIMIT=65536, LINE=512, OUT=4096;
 char begin[32]{},end[32]{},line[LINE+1]{},text[OUT+1]{},stray[41]{};unsigned n=0,used=0,total=0;bool begun=false,done=false,error=false,pong=false,truncated=false,needPong=false;
 void reset(const char* id,bool ping){n=used=total=0;begun=done=error=pong=truncated=false;line[0]=text[0]=stray[0]=0;snprintf(begin,sizeof begin,"@C5 BEGIN %s",id);snprintf(end,sizeof end,"@C5 END %s",id);needPong=ping;}
 void push(unsigned char c){if(done||error)return;if(c==0){error=true;return;}if(++total>LIMIT){error=true;return;}if(c!='\n'){if(n==LINE){error=true;return;}line[n++]=char(c);return;}if(n&&line[n-1]=='\r')--n;line[n]=0;
  if(!begun){if(!strcmp(line,begin))begun=true;else if(!stray[0]){unsigned k=0;for(unsigned i=0;i<n&&k<40;++i){unsigned char v=(unsigned char)line[i];stray[k++]=(v>=32&&v<=126)?char(v):'.';}stray[k]=0;}}
  else if(!strcmp(line,end)){done=!needPong||pong;error=!done;}
  else if(!strncmp(line,"@C5 ",4))error=true;
  else {if(!strcmp(line,"PONG")||!strcmp(line,"PONG FROM ESP32-C5"))pong=true;for(unsigned i=0;i<n;++i){unsigned char v=line[i];if(used<OUT)text[used++]=(v>=32&&v<=126)?char(v):'.';else truncated=true;}if(used<OUT)text[used++]='\n';else truncated=true;text[used]=0;}
  n=0;
 }
};
}
