#pragma once
#include <cstring>
#include <cstdio>
// Mode order and names adapted from geo-tp/ESP32-Bit-Pirate v1.8
// src/Enums/ModeEnum.h (MIT, Copyright (c) 2025; see UPSTREAM-LICENSE.txt).
// Mode 26 is the independent BitPirateC5WirelessExpander extension.
namespace NH {
struct CompatMode { const char* name; const char* availability; bool selectable; };
constexpr CompatMode compatModes[]={
 {"HIZ","Logical idle; not electrical pin certification",true},
 {"1WIRE","Driver not integrated",false},{"UART","Driver not integrated",false},
 {"HDUART","Driver not integrated",false},{"I2C","BUS INFO only",true},
 {"SPI","Driver not integrated",false},{"2WIRE","Driver not integrated",false},
 {"3WIRE","Driver not integrated",false},{"DIO","Driver not integrated",false},
 {"LED","Driver not integrated",false},{"INFRARED","Driver not integrated",false},
 {"USB","Generic USB instrument not integrated",false},
 {"BLUETOOTH","Existing BLE bench subset",true},{"WIFI","Existing S3 network subset",true},
 {"JTAG","Driver not integrated",false},{"I2S","Driver not integrated",false},
 {"CAN","Driver not integrated",false},{"ETHERNET","Driver not integrated",false},
 {"SUBGHZ","Generic driver not integrated",false},{"RFID","Not equivalent to NFC bench",false},
 {"RF24","Driver not integrated",false},{"FM","Driver not integrated",false},
 {"CELL","Driver not integrated",false},{"LORA","Existing bench subset",true},
 {"EXPANDER","Wired driver not integrated",false},{"WEXP","Existing framed C5 diagnostics",true}
};
static_assert(sizeof compatModes/sizeof compatModes[0]==26,"Mode numbering");
inline unsigned compatNumber(const char* s){
 if(!s||!*s)return 0;
 if(!strcmp(s,"WIRELESS EXPANDER")||!strcmp(s,"ESP32-C5 BRIDGE")||!strcmp(s,"C5 BRIDGE"))return 26;
 unsigned n=0;bool digits=true;for(const char* c=s;*c;++c){if(*c<'0'||*c>'9'){digits=false;break;}n=n*10+unsigned(*c-'0');if(n>26)return 0;}
 if(digits)return n;
 for(unsigned i=0;i<26;++i)if(!strcmp(s,compatModes[i].name))return i+1;
 return 0;
}
inline const char* scopedDiagnostic(unsigned mode,const char* cmd){
 // SCAN, STOP and STATUS are universal words; a mode only decides what they act on.
 if(mode==26){
  if(!strcmp(cmd,"SCAN"))return "C5 WIFI SCAN24";
  if(!strcmp(cmd,"STOP"))return "C5 CANCEL";
  if(!strcmp(cmd,"PING"))return "C5 PING";
  if(!strcmp(cmd,"VERSION"))return "C5 VERSION";
  if(!strcmp(cmd,"STATUS"))return "C5 STATUS";
  if(!strcmp(cmd,"INFO"))return "C5 REMOTE INFO";
  if(!strcmp(cmd,"MEMORY"))return "C5 MEMORY";
  if(!strcmp(cmd,"NETINFO"))return "C5 NETINFO";
  if(!strcmp(cmd,"UPTIME"))return "C5 UPTIME";
  if(!strcmp(cmd,"RESULT"))return "C5 RESULT";
  if(!strcmp(cmd,"CANCEL"))return "C5 CANCEL";
  if(!strcmp(cmd,"CAPS"))return "C5 CAPS";
  if(!strcmp(cmd,"COMMANDS"))return "C5 COMMANDS";
  if(!strcmp(cmd,"CHANNEL"))return "C5 CHANNEL";
  if(!strcmp(cmd,"TIME"))return "C5 TIME";
  if(!strcmp(cmd,"BRIDGE STATUS"))return "C5 BRIDGE STATUS";
  if(!strcmp(cmd,"WIFI HELP"))return "C5 WIFI HELP";
  if(!strcmp(cmd,"SCAN 24")||!strcmp(cmd,"SCAN24")||!strcmp(cmd,"WIFI SCAN24")||!strcmp(cmd,"WIFI SCAN 24")||!strcmp(cmd,"WIFI SCAN 2.4"))return "C5 WIFI SCAN24";
  if(!strcmp(cmd,"SCAN 5")||!strcmp(cmd,"SCAN5")||!strcmp(cmd,"WIFI SCAN5")||!strcmp(cmd,"WIFI SCAN 5"))return "C5 WIFI SCAN5";
  // v6.9 experimental: Zigbee/Thread (802.15.4) diagnostics on the C5's
  // native radio. See BitPirateC5WirelessExpander docs/EXPERIMENTAL-v6.9-
  // ZIGBEE-THREAD.md. Passed through only; the C5 firmware itself decides
  // whether it recognizes these (requires its NH_ZIGBEE_EXPERIMENTAL build).
  if(!strcmp(cmd,"ZB STATUS"))return "C5 ZB STATUS";
  if(!strcmp(cmd,"ZB SCAN"))return "C5 ZB SCAN";
 }
 if(mode==13){if(!strcmp(cmd,"SCAN"))return "BLE SCAN";if(!strcmp(cmd,"STOP"))return "BLE CANCEL";if(!strcmp(cmd,"STATUS"))return "BLE STATUS";}
 if(mode==14){if(!strcmp(cmd,"STATUS"))return "NETINFO";if(!strcmp(cmd,"STOP"))return "SURVEY CANCEL";}
 if(mode==5&&!strcmp(cmd,"STATUS"))return "BUS INFO";
 if(mode==24){if(!strcmp(cmd,"SCAN"))return "LORA RX";if(!strcmp(cmd,"RX"))return "LORA RX";if(!strcmp(cmd,"INIT"))return "LORA INIT";if(!strcmp(cmd,"STOP"))return "LORA STOP";if(!strcmp(cmd,"STATUS"))return "LORA STATUS";}
 return strcmp(cmd,"SCAN")?cmd:"SURVEY START";
}
}
