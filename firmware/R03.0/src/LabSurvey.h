#pragma once
#include "SurveyRows.h"
namespace NHLab {
constexpr unsigned PAGE_ROWS=8;
inline bool pageNumber(const char* s,unsigned& page){if(s[0]>='1'&&s[0]<='4'&&!s[1]){page=unsigned(s[0]-'0');return true;}return false;}
inline void ssidHex(const char* ssid,char (&hex)[65]){const char* digits="0123456789ABCDEF";unsigned i=0;for(;i<32&&ssid[i];++i){unsigned c=(unsigned char)ssid[i];hex[i*2]=digits[c>>4];hex[i*2+1]=digits[c&15];}hex[i*2]=0;}
inline bool rowText(const NH::SurveyAP& a,char* out,size_t n){char mac[18],hex[65];NH::bssidText(a.bssid,mac);ssidHex(a.ssid,hex);int used=snprintf(out,n,"AP|%s|%s|%ld|%u|%s|%s\n",a.remote?"C5":"S3",mac,(long)a.rssi,unsigned(a.channel),NH::authText(a.auth),hex);return used>=0&&size_t(used)<n;}
}
