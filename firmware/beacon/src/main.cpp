// BEACON on a Heltec WiFi LoRa 32 V3 (ESP32-S3 + SX1262). See README.md. Wi-Fi and Bluetooth stay off.
#include <Arduino.h>
#include <SPI.h>
#include <Wire.h>
#include <RadioLib.h>
#include <U8g2lib.h>
#include "Beacon.h"
namespace {
constexpr int BUTTON=0,OLED_SDA=17,OLED_SCL=18,OLED_RST=21,VEXT=36,NSS=8,SCK_PIN=9,MOSI_PIN=10,MISO_PIN=11,RADIO_RST=12,BUSY=13,DIO1=14;
SX1262 radio=new Module(NSS,DIO1,RADIO_RST,BUSY);
U8G2_SSD1306_128X64_NONAME_F_HW_I2C oled(U8G2_R0,OLED_RST,OLED_SCL,OLED_SDA);
NH::Beacon::Node node;NH::Beacon::Button button;
volatile bool irq=false;uint32_t sendingSince=0;char faultText[43]{};
void IRAM_ATTR onRadio(){irq=true;}
bool ok(const char* what,int16_t code){
 if(code==RADIOLIB_ERR_NONE)return true;
 snprintf(faultText,sizeof faultText,"%s CODE %d",what,code);node.fault=faultText;node.sending=false;node.guard.clear();
 radio.standby();Serial.printf("FAULT %s\n",faultText);return false;
}
void listen(){irq=false;ok("RECEIVE",radio.startReceive());}
void draw(uint32_t now){
 static char shown[NH::Beacon::ROWS][NH::Beacon::COLS+1]{{'\1'}};char r[NH::Beacon::ROWS][NH::Beacon::COLS+1];
 node.screen(now,r);if(!memcmp(shown,r,sizeof r))return;memcpy(shown,r,sizeof r);
 oled.clearBuffer();for(size_t i=0;i<NH::Beacon::ROWS;++i)oled.drawStr(1,12+int(i)*16,r[i]);oled.sendBuffer();
}
void status(){
 const auto& p=node.profile;
 Serial.printf("BEACON khz=%u bw=%u sf=%u cr=4/%u sync=%02X preamble=%u dbm=%d heard=%lu bad=%lu sent=%lu %s\n",p.khz,p.bw,p.sf,p.cr,p.sync,p.preamble(),NH::Beacon::POWER_DBM,
  (unsigned long)node.heard,(unsigned long)node.bad,(unsigned long)node.sent,node.fault?node.fault:"READY");
}
}
void setup(){
 Serial.begin(115200);pinMode(BUTTON,INPUT_PULLUP);
 pinMode(VEXT,OUTPUT);digitalWrite(VEXT,LOW);delay(50);oled.begin();oled.setFont(u8g2_font_9x15B_tf); // VEXT powers the display
 if(!NH::Beacon::benchProfile(node.profile)){node.fault="NO BENCH TX PROFILE";status();return;}
 SPI.begin(SCK_PIN,MISO_PIN,MOSI_PIN,NSS);const auto& p=node.profile;
 // The board's oscillator needs 1.8 V from DIO3 and the DC-DC regulator; RadioLib switches the antenna with DIO2.
 if(ok("START",radio.begin(p.khz/1000.0f,float(p.bw),p.sf,p.cr,p.sync,NH::Beacon::POWER_DBM,p.preamble(),1.8f,false))){radio.setDio1Action(onRadio);listen();}
 status();
}
void loop(){
 const uint32_t now=millis();
 node.guard.expire(now); // an arm nobody used is over, also after the clock wraps
 if(button.pressed(digitalRead(BUTTON)==LOW,now)&&node.press(now)==NH::Beacon::Node::Do::Send){
  char text[NH::Beacon::TEXT+1];const size_t n=node.reply(text,sizeof text);irq=false;sendingSince=now;draw(now);
  if(ok("SEND",radio.startTransmit(reinterpret_cast<uint8_t*>(text),n)))Serial.printf("TX n=%lu text=\"%s\"\n",(unsigned long)node.sent+1,text);
 }
 if(node.sending){
  if(irq){irq=false;node.sending=false;if(ok("SEND END",radio.finishTransmit())){++node.sent;Serial.println("TX DONE");listen();}}
  else if(now-sendingSince>5000){node.sending=false;radio.standby();Serial.println("TX TIMEOUT");listen();}
 }else if(irq&&!node.fault){
  irq=false;uint8_t data[255];size_t n=radio.getPacketLength();if(n>sizeof data)n=sizeof data;const int16_t code=radio.readData(data,n);
  if(code==RADIOLIB_ERR_NONE){node.received(data,n,radio.getRSSI(),radio.getSNR(),now);char b[200];if(node.line(b,sizeof b))Serial.println(b);}
  else{++node.bad;Serial.printf("RX BAD code=%d\n",code);}
  listen();
 }
 while(Serial.available())if(Serial.read()=='?')status(); // USB can ask, never transmit
 draw(now);delay(2);
}
