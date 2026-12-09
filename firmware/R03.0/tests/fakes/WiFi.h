#pragma once
#include <string>
#include <cstdint>
#include <cctype>
#include <vector>
constexpr int WIFI_SCAN_RUNNING=-1, WIFI_SCAN_FAILED=-2;
enum {WIFI_OFF,WIFI_STA,WIFI_AP}; enum {WL_DISCONNECTED,WL_CONNECTED};
enum {WIFI_AUTH_OPEN,WIFI_AUTH_WEP,WIFI_AUTH_WPA_PSK,WIFI_AUTH_WPA2_PSK,WIFI_AUTH_WPA_WPA2_PSK,WIFI_AUTH_WPA2_ENTERPRISE,WIFI_AUTH_WPA3_PSK,WIFI_AUTH_WPA2_WPA3_PSK,WIFI_AUTH_WAPI_PSK,WIFI_AUTH_OWE};
struct FakeWiFi {int st=WL_DISCONNECTED,modeValue=WIFI_OFF,starts=0,stops=0;bool modeOK=true,disconnectOK=true;std::string selected,secret;
 void persistent(bool){} void setAutoReconnect(bool){} bool mode(int m){modeValue=m;if(m==WIFI_OFF){++stops;st=WL_DISCONNECTED;}return modeOK;}
 bool disconnect(bool,bool,unsigned long=100){if(!disconnectOK)return false;st=WL_DISCONNECTED;return true;}
 int begin(const char* s,const char* p){selected=s;secret=p;st=WL_DISCONNECTED;++starts;return st;}
 struct AP{std::string name;int rssi,channel,auth;uint8_t bssid[6]{};};std::vector<AP> results;int scanState=WIFI_SCAN_FAILED;
 int scanNetworks(bool,bool,bool,unsigned){scanState=WIFI_SCAN_RUNNING;return scanState;}int scanComplete(){return scanState;}void scanDelete(){scanState=WIFI_SCAN_FAILED;}
 std::string SSID(int i){return results[i].name;}int RSSI(int i){return results[i].rssi;}int channel(int i){return results[i].channel;}int encryptionType(int i){return results[i].auth;}const uint8_t* BSSID(int i){return results[i].bssid;}
 int status(){return st;} std::string SSID(){return selected;}
};
inline FakeWiFi WiFi;
struct Keyboard_Class{struct KeysState{bool del=false,enter=false;std::vector<char> word;};};
