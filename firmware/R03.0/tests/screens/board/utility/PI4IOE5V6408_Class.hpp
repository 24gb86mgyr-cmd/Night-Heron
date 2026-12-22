#pragma once
namespace m5 {
struct TestI2C {int getSDA(){return 8;}int getSCL(){return 9;}bool scanID(int,int){return true;}};static TestI2C In_I2C;
struct PI4IOE5V6408_Class {PI4IOE5V6408_Class(int,int,TestI2C*){}bool begin(){return true;}bool setDirection(int,bool){return true;}bool setHighImpedance(int,bool){return true;}bool digitalWrite(int,bool){return true;}};
}
