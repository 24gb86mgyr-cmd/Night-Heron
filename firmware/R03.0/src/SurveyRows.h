#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cstdlib>
namespace NH {
enum class Auth:uint8_t {Unknown,Open,Wep,Wpa,Wpa2,WpaMixed,Enterprise,Wpa3,Wpa23,Wapi,Owe};
inline const char* authText(Auth a){switch(a){case Auth::Open:return "OPEN";case Auth::Wep:return "WEP";case Auth::Wpa:return "WPA";case Auth::Wpa2:return "WPA2";case Auth::WpaMixed:return "WPA2M";case Auth::Enterprise:return "ENT";case Auth::Wpa3:return "WPA3";case Auth::Wpa23:return "WPA23";case Auth::Wapi:return "WAPI";case Auth::Owe:return "OWE";default:return "?";}}
inline Auth remoteAuth(const char* s){struct Entry{const char* text;Auth auth;};const Entry names[]={{"OPEN",Auth::Open},{"WEP",Auth::Wep},{"WPA",Auth::Wpa},{"WPA2",Auth::Wpa2},{"WPA/WPA2",Auth::WpaMixed},{"WPA2-ENT",Auth::Enterprise},{"WPA3-ENT",Auth::Enterprise},{"WPA3",Auth::Wpa3},{"WPA2/WPA3",Auth::Wpa23},{"WAPI",Auth::Wapi},{"OWE",Auth::Owe}};for(const auto& e:names)if(!strcmp(s,e.text))return e.auth;return Auth::Unknown;}
struct SurveyAP {char ssid[33]{};int32_t rssi=0;uint8_t channel=0,bssid[6]{};Auth auth=Auth::Unknown;bool remote=false;};
inline bool hasBssid(const uint8_t* b){unsigned sum=0;for(unsigned i=0;i<6;++i)sum|=b[i];return sum!=0&&!(b[0]&1);}
inline void bssidText(const uint8_t* b,char (&out)[18]){if(!hasBssid(b)){snprintf(out,sizeof out,"UNKNOWN");return;}snprintf(out,sizeof out,"%02X:%02X:%02X:%02X:%02X:%02X",unsigned(b[0]),unsigned(b[1]),unsigned(b[2]),unsigned(b[3]),unsigned(b[4]),unsigned(b[5]));}
inline int surveyHexDigit(char c){return c>='0'&&c<='9'?c-'0':c>='A'&&c<='F'?c-'A'+10:c>='a'&&c<='f'?c-'a'+10:-1;}
inline bool numberField(const char*& p,long& n,long lo,long hi){const char* start=p;if(*p=='-')++p;if(*p<'0'||*p>'9')return false;unsigned digits=0;long value=0;while(*p>='0'&&*p<='9'){if(++digits>4)return false;value=value*10+*p++-'0';}n=*start=='-'?-value:value;return n>=lo&&n<=hi;}
inline bool consume(const char*& p,const char* literal){size_t n=strlen(literal);if(strncmp(p,literal,n))return false;p+=n;return true;}
// Parses the existing C5 diagnostic text, not an executable command. Remote SSIDs are display-only.
inline bool parseScanRow(const char* line,SurveyAP& out){const char* split=strstr(line," | BSSID: ");if(!split||split-line>32)return false;SurveyAP a{};size_t len=size_t(split-line);memcpy(a.ssid,line,len);if(!strcmp(a.ssid,"<hidden>")||!strcmp(a.ssid,"[hidden]"))a.ssid[0]=0;const char* p=split+10;for(unsigned i=0;i<6;++i){if(!p[0]||!p[1])return false;int h=surveyHexDigit(p[0]),l=surveyHexDigit(p[1]);if(h<0||l<0)return false;a.bssid[i]=uint8_t((h<<4)|l);p+=2;if(i!=5&&*p++!=':')return false;}if(!hasBssid(a.bssid)||!consume(p," | RSSI: "))return false;long r=0,ch=0;if(!numberField(p,r,-127,0)||!consume(p," | CH: ")||!numberField(p,ch,1,196)||!consume(p," | "))return false;bool five=consume(p,"5 GHz | ");if(!five&&!consume(p,"2.4 GHz | "))return false;if((five&&ch<=14)||(!five&&ch>14)||!*p||strlen(p)>24)return false;a.channel=uint8_t(ch);a.rssi=int32_t(r);a.auth=remoteAuth(p);a.remote=true;out=a;return true;}
struct SurveyRows {static constexpr unsigned CAP=32;SurveyAP rows[CAP]{};unsigned count=0;bool clipped=false;
 void clear(){count=0;clipped=false;}
 void add(const SurveyAP& a){if(hasBssid(a.bssid)){for(unsigned i=0;i<count;++i){if(!memcmp(a.bssid,rows[i].bssid,6)&&(a.channel>14)==(rows[i].channel>14)){if(rows[i].rssi>=a.rssi)return;for(unsigned j=i+1;j<count;++j)rows[j-1]=rows[j];--count;break;}}}unsigned pos=0;while(pos<count&&rows[pos].rssi>=a.rssi)++pos;if(count==CAP){clipped=true;if(pos==CAP)return;}else ++count;for(unsigned j=count-1;j>pos;--j)rows[j]=rows[j-1];rows[pos]=a;}
};
struct RemoteParse {unsigned parsed=0,matching=0;bool complete=false,hasMatching=false,malformed=false;};
inline RemoteParse mergeRemote5(const char* text,SurveyRows& dest){RemoteParse r;char line[513];for(const char* p=text;*p;){const char* end=strchr(p,'\n');if(!end)break;size_t n=size_t(end-p);if(n>=sizeof line){r.malformed=true;p=end+1;continue;}memcpy(line,p,n);line[n]=0;p=end+1;if(!strcmp(line,"SCAN COMPLETE")){r.complete=true;break;}if(!strncmp(line,"Matching APs: ",14)){const char* q=line+14;long m=0;if(numberField(q,m,0,9999)&&!*q){r.matching=unsigned(m);r.hasMatching=true;}else r.malformed=true;continue;}if(strstr(line," | BSSID: ")){SurveyAP a;if(parseScanRow(line,a)&&a.channel>14){dest.add(a);++r.parsed;}else r.malformed=true;}}return r;}
}
