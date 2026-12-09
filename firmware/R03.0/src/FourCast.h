#pragma once
#include <cstring>
#include <cstdio>
namespace NH {
// Only a five-digit US postal code crosses the existing C5 transport.
inline bool validWeatherZip(const char* z){
 if(!z||strlen(z)!=5)return false;
 for(unsigned i=0;i<5;++i)if(z[i]<'0'||z[i]>'9')return false;
 return true;
}
inline bool weatherRequest(const char* cmd){return cmd&&(!strcmp(cmd,"4CAST")||!strncmp(cmd,"4CAST ",6));}
inline bool makeWeatherRequest(const char* cmd,char* out,size_t cap){
 if(!weatherRequest(cmd))return false;
 const char* z=cmd[5]?cmd+6:"02129";
 if(!validWeatherZip(z))return false;
 int n=snprintf(out,cap,"4CAST %s",z);return n>=0&&size_t(n)<cap;
}
}
