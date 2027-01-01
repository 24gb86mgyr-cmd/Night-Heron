#pragma once
// Synchronous access from the guarded foreground loop only.
namespace NH {
struct SharedSd {
 bool mounted=false;
 bool begin(){
  if(BenchRadio::active()||BenchRadio::switchEnabled||BenchRadio::fault||NHMesh::active())return false;
 pinMode(5,OUTPUT);digitalWrite(5,HIGH);pinMode(12,OUTPUT);digitalWrite(12,HIGH);
 if(!BenchRadio::spiStarted){BenchRadio::capSPI.begin(40,39,14,5);BenchRadio::spiStarted=true;}
 if(!SD.begin(12,BenchRadio::capSPI,4000000)){SD.end();digitalWrite(12,HIGH);return false;}
  mounted=true;return true;
 }
 ~SharedSd(){if(mounted){SD.end();digitalWrite(12,HIGH);}}
};
}
