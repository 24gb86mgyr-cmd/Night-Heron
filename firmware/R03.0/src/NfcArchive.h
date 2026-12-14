#pragma once
// Explicit metadata archive, not a sector dump or emulation image.
// Share the already assigned CAP HSPI bus and use SD chip select G12.
namespace NHArchive {
inline const char* save(){
 pinMode(5,OUTPUT);digitalWrite(5,HIGH);pinMode(12,OUTPUT);digitalWrite(12,HIGH);
 if(!BenchRadio::spiStarted){BenchRadio::capSPI.begin(40,39,14,5);BenchRadio::spiStarted=true;}
 if(!SD.begin(12,BenchRadio::capSPI,4000000)){SD.end();digitalWrite(12,HIGH);return "SD MOUNT FAILED";}
 const char* result="SD WRITE FAILED";
 if(SD.exists("/night-heron")||SD.mkdir("/night-heron")){
  char path[64],row[240];
  int n=snprintf(row,sizeof row,"schema=nh-nfc-observation-1\ntype=%s\nATQA=%04X\nSAK=%02X\nuser_bytes=%u\ntotal_bytes=%u\nndef_records=%u\n",Nfc::type,Nfc::atqa,Nfc::sak,Nfc::userBytes,Nfc::totalBytes,Nfc::recordCount);
  snprintf(path,sizeof path,"/night-heron/nfc-%08lx.txt",(unsigned long)esp_random());
  if(n>0&&n<int(sizeof row)&&!SD.exists(path)){
   File f=SD.open(path,FILE_WRITE);
   if(f){size_t wrote=f.write((const uint8_t*)row,size_t(n));f.flush();f.close();
    File check=SD.open(path,FILE_READ);char back[240]{};bool ok=check&&check.size()==size_t(n)&&check.read((uint8_t*)back,size_t(n))==size_t(n)&&!memcmp(back,row,size_t(n));if(check)check.close();
    if(wrote==size_t(n)&&ok)result="SD OBSERVATION VERIFIED";else SD.remove(path);
   }
  }
 }
 SD.end();digitalWrite(12,HIGH);return result;
}
}
