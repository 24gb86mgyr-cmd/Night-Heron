#pragma once
#include <Arduino.h>
constexpr int WIFI_SCAN_RUNNING=-1, WIFI_SCAN_FAILED=-2;
enum {WIFI_OFF,WIFI_STA,WIFI_AP}; enum {WL_DISCONNECTED,WL_CONNECTED};
enum {WIFI_AUTH_OPEN,WIFI_AUTH_WEP,WIFI_AUTH_WPA_PSK,WIFI_AUTH_WPA2_PSK,WIFI_AUTH_WPA_WPA2_PSK,WIFI_AUTH_WPA2_ENTERPRISE,WIFI_AUTH_WPA3_PSK,WIFI_AUTH_WPA2_WPA3_PSK,WIFI_AUTH_WAPI_PSK,WIFI_AUTH_OWE};
struct IPAddress{uint8_t b[4];String toString()const{char s[20];snprintf(s,20,"%u.%u.%u.%u",b[0],b[1],b[2],b[3]);return String(s);}operator uint32_t()const{return 1;}};
struct FakeWiFi{int st=WL_DISCONNECTED,modeValue=WIFI_OFF;
 void persistent(bool){}void setAutoReconnect(bool){}void setSleep(bool){}bool mode(int m){modeValue=m;return true;}int getMode(){return modeValue;}
 bool disconnect(bool=false,bool=false,unsigned long=100){st=WL_DISCONNECTED;return true;}int begin(const char*,const char*){return st;}
 int scanNetworks(bool,bool,bool,unsigned){return -1;}int scanComplete(){return -1;}void scanDelete(){}
 String SSID(int){return "";}int RSSI(int){return 0;}int channel(int){return 1;}int encryptionType(int){return 0;}const uint8_t* BSSID(int){static uint8_t z[6]{};return z;}
 int RSSI(){return -58;}int channel(){return 6;}int status(){return st;}String SSID(){return "BENCH-NET";}String macAddress(){return "00:11:22:33:44:55";}
 IPAddress localIP(){return {{192,0,2,190}};}IPAddress gatewayIP(){return {{192,0,2,1}};}IPAddress subnetMask(){return {{255,255,255,0}};}IPAddress dnsIP(int=0){return {{192,0,2,1}};}IPAddress softAPIP(){return {{192,0,2,1}};}
 bool softAP(const char*,const char*,int=1,int=0,int=1){return true;}bool softAPdisconnect(bool){return true;}int softAPgetStationNum(){return 0;}};
inline FakeWiFi WiFi;
