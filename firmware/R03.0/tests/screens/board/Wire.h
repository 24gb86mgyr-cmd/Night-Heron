#pragma once
struct FakeWire{bool begin(int=0,int=0,int=0){return true;}void end(){}void setTimeOut(int){}void beginTransmission(int){}int endTransmission(){return 2;}};inline FakeWire Wire;
