#include <initializer_list>
#include <cassert>
#include <cstring>
#include <cstdio>
#include "../src/LabContract.h"
#include "../src/LabSurvey.h"
#include "../src/Navigation.h"
#include "../src/ScopedList.h"
#include "../src/RadioPolicy.h"
int main(){
 // Stage 4: Dictionary is no longer a Mode (folded into Standalone as the Fn+D overlay), so
 // NHLab::modules shrank to match -- Settings is now the last entry; check it instead to keep
 // verifying the positional alignment between Mode and NHLab::modules holds through the end.
 assert(NHLab::COUNT==NH::MODE_COUNT);assert(!strcmp(NHLab::modules[unsigned(NH::Mode::Network)].id,"wifi"));assert(!strcmp(NHLab::modules[unsigned(NH::Mode::Settings)].title,"SETTINGS"));
 // Stage 5: the Lab's console module is folded into wifi (titled NETWORK); no module is "console".
 assert(NHLab::COUNT==8&&!strcmp(NHLab::modules[unsigned(NH::Mode::Network)].title,"NETWORK"));for(unsigned i=0;i<NHLab::COUNT;++i)assert(strcmp(NHLab::modules[i].id,"console"));assert(NHLab::GREEN==NHLab::rgb(155,255,92));assert(strlen(NHLab::ID)==16);
 unsigned p=0;assert(NHLab::pageNumber("1",p)&&p==1);assert(NHLab::pageNumber("4",p)&&p==4);for(auto invalid:{"","0","5","12","1 ","-1","X"})assert(!NHLab::pageNumber(invalid,p));
 NH::SurveyAP a{};strcpy(a.ssid,"A|\nNH> ");a.bssid[0]=2;a.bssid[5]=1;a.rssi=-42;a.channel=11;a.auth=NH::Auth::Wpa2;char b[140];assert(NHLab::rowText(a,b,sizeof b));assert(!strcmp(b,"AP|S3|02:00:00:00:00:01|-42|11|WPA2|417C0A4E483E20\n"));a.remote=true;a.channel=44;memset(a.ssid,'z',32);a.ssid[32]=0;assert(NHLab::rowText(a,b,sizeof b));assert(strlen(b)<140);assert(!NHLab::rowText(a,b,10));assert(NH::scopeMatch(NH::ListScope::Wifi,"SURVEY STATUS"));assert(NH::UserAliases::reserved("SURVEY"));assert(NH::UserAliases::reserved("LAB"));puts("PASS shared module order, palette, survey bounds, SSID escaping, alias reservations and scoped list");
}
