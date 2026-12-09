#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
static bool dirty=false; static uint32_t clockMs=0; uint32_t millis(){return clockMs;}
#include "../src/NHNetwork.h"
#include "../src/NetworkSurvey.h"
int main(){Net::load(0);assert(Survey::start(0));assert(Net::station&&Survey::running);WiFi.results={{"low",-90,1,3},{"strong",-30,6,3,{2,1,2,3,4,5}},{"middle",-60,11,0}};WiFi.scanState=3;Survey::tick(4000);assert(!Survey::running&&!Net::station&&Survey::count==3);assert(!strcmp(Survey::rows[0].ssid,"strong"));assert(Survey::rows[0].bssid[0]==2&&Survey::rows[0].auth==NH::Auth::Wpa2);Survey::move(1);assert(Survey::selected==1);Survey::choose();assert(Net::input==2&&!strcmp(Net::ssid,"middle"));Net::erase();assert(Survey::start(5000));Survey::tick(20000);assert(!Survey::running&&!Net::station);Net::bootHold=true;assert(!Survey::start(21000));Net::bootHold=false;Net::station=true;WiFi.modeOK=false;assert(!Net::stop()&&Net::station);// Exercise the remote completion state using a framed fixture, without a real socket.
WiFi.modeOK=true;Net::station=Net::wasConnected=true;WiFi.st=WL_CONNECTED;Survey::table.clear();NH::SurveyAP local{};local.channel=6;local.rssi=-50;local.bssid[0]=2;local.bssid[5]=1;Survey::table.add(local);
Survey::running=Survey::remoteActive=true;Survey::started=Survey::remoteAt=C5::started=30000;C5::automatic=false;C5::phase=0;C5::frame.done=true;C5::frame.error=C5::frame.truncated=false;strcpy(C5::frame.text,"Lab5 | BSSID: 02:00:00:00:00:02 | RSSI: -38 | CH: 44 | 5 GHz | WPA2\nMatching APs: 1\nSCAN COMPLETE\n");Survey::tick(35000);assert(!Survey::running&&Survey::count==2&&Survey::rows[0].remote);assert(!Survey::canConnect());assert(!strcmp(Survey::message,"PARTIAL / CHECK C5")); // localOK false from prior timeout
Survey::running=Survey::remoteActive=true;Survey::localOK=true;Survey::started=Survey::remoteAt=C5::started=40000;C5::phase=0;Survey::tick(41000);assert(!strcmp(Survey::message,"DUAL BAND COMPLETE"));
Survey::running=Survey::remoteActive=true;Survey::started=Survey::remoteAt=C5::started=50000;C5::phase=3;C5::fd=-1;Survey::tick(65000);assert(!Survey::running&&!C5::phase&&!strcmp(Survey::message,"PARTIAL / 15S TIMEOUT"));
Survey::running=Survey::remoteActive=true;Survey::started=Survey::remoteAt=C5::started=66000;C5::phase=3;Survey::stop();assert(!Survey::running&&!C5::phase&&!strcmp(Survey::message,"SCAN CANCELLED"));
puts("PASS async survey ordering, selection, timeout, brownout hold, remote completion/cancellation and failed shutdown");}
