// The real main.cpp on the simulated Cardputer of tests/screens, with its USB console on stdin and stdout.
// lab/sync/test_firmware.py connects the Lab to it, so the two are tested against each other, not against copies.
#include <Arduino.h>
uint32_t simNow=1000;
#include "PanelText.h"
#include <M5Cardputer.h>
SimCardputer M5Cardputer;
#include FIRMWARE
#include <poll.h>
#include <unistd.h>
int main(){
 setup();Serial.wired=true;
 for(;;){
  pollfd p{0,POLLIN,0};
  if(poll(&p,1,2)>0){char b[512];const ssize_t n=read(0,b,sizeof b);if(n<=0)return 0;Serial.in.append(b,size_t(n));}
  simNow+=20;loop();
  if(!Serial.out.empty()){if(write(1,Serial.out.data(),Serial.out.size())<0)return 0;Serial.out.clear();}
 }
}
