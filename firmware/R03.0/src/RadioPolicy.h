#pragma once
#include <stdint.h>
#include <stddef.h>
#include <cstring>
#include <cstdio>
namespace NH {
constexpr uint32_t RADIO_RX_MS=120000, GPS_ACQUIRE_MS=600000;
enum class RadioPage:uint8_t { Receive, Position, Profile, Test, Count };
inline RadioPage radioPageMove(RadioPage page,int step){return RadioPage((int(page)+(step<0?3:1))%4);}
inline unsigned remainingSeconds(uint32_t now,uint32_t started,uint32_t budget){uint32_t age=now-started;return age>=budget?0:unsigned((budget-age+999)/1000);}

struct RadioProfile {
 unsigned khz=915000,bw=125,sf=9,cr=7,sync=0x12;
 bool parse(const char* s){unsigned f,b,k,c;char w[3]{},extra; if(sscanf(s,"%6u %3u %2u %1u %2[0123456789ABCDEF] %c",&f,&b,&k,&c,w,&extra)!=5||strlen(w)!=2||strlen(s)>24)return false;
 if(f<868000||f>923000||!(b==125||b==250||b==500)||k<7||k>12||c<5||c>8)return false;
 unsigned sw=0;if(sscanf(w,"%x",&sw)!=1)return false;khz=f;bw=b;sf=k;cr=c;sync=sw;return true;}
 unsigned preamble()const{return sync==0x2B?16:8;}
 bool meshLongFast()const{return khz==906875&&bw==250&&sf==11&&cr==5&&sync==0x2B;}
 // Restricted US bench profile. This is not a certification of regulatory compliance.
 bool txProfile()const{return sync!=0x2B&&khz>=902500&&khz<=922500&&bw==500&&sf<=10;}
 // Why txProfile() refuses, naming the PROFILE-tab field to change; nullptr when eligible. 23 columns max.
 const char* txBlock()const{if(txProfile())return nullptr;if(sync==0x2B)return "SYNC 2B RX ONLY: SET 12";if(bw!=500)return "SET BANDWIDTH 500 kHz";if(sf>10)return "SET SPREADING SF7-SF10";return "SET FREQUENCY 903-922";}
};
// The Preset row of RADIO / PROFILE, as LORA CONFIG arguments. BENCH RX is the boot default. BENCH TX is
// the bench transmit profile ARGUS approved and HERON set by hand on the ADV (22 Dec). Choosing a
// preset goes through LORA CONFIG, which disarms TX.
struct RadioPreset{const char* name;const char* config;};
constexpr RadioPreset radioPresets[]={{"BENCH RX","915000 125 9 7 12"},{"BENCH TX","915000 500 9 7 12"},{"US LONGFAST","906875 250 11 5 2B"}};
constexpr int PRESETS=sizeof(radioPresets)/sizeof(radioPresets[0]);
inline int presetIndex(const RadioProfile& p){for(int i=0;i<PRESETS;++i){RadioProfile q;if(q.parse(radioPresets[i].config)&&q.khz==p.khz&&q.bw==p.bw&&q.sf==p.sf&&q.cr==p.cr&&q.sync==p.sync)return i;}return -1;}
inline const char* presetName(const RadioProfile& p){const int i=presetIndex(p);return i<0?"CUSTOM":radioPresets[i].name;}
inline const char* nextPreset(const RadioProfile& p){return radioPresets[(presetIndex(p)+1)%PRESETS].config;}
inline int hexDigit(char c){return c>='0'&&c<='9'?c-'0':c>='A'&&c<='F'?c-'A'+10:-1;}
inline size_t decodePayload(const char* s,uint8_t* dest,size_t cap){size_t n=strlen(s);if(!n||n%2||n/2>cap)return 0;for(size_t i=0;i<n/2;i++){int a=hexDigit(s[i*2]),b=hexDigit(s[i*2+1]);if(a<0||b<0)return 0;dest[i]=uint8_t(a*16+b);}return n/2;}
struct TxGuard {bool armed=false,sent=false;uint32_t armedAt=0,last=0;void arm(uint32_t n){armed=true;armedAt=n;}void clear(){armed=false;}bool expire(uint32_t n){if(!armed||uint32_t(n-armedAt)<30000)return false;armed=false;return true;}bool available(uint32_t n)const{return armed&&uint32_t(n-armedAt)<30000&&(!sent||uint32_t(n-last)>=10000);}bool consume(uint32_t n){if(!available(n))return false;clear();sent=true;last=n;return true;}};
}
