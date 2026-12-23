#pragma once
#include <cstdint>
#include <cstddef>
#include <cstdio>
#include <cstring>
struct Print{
 virtual ~Print(){}virtual size_t write(uint8_t c){return write(&c,1);}virtual size_t write(const uint8_t*,size_t){return 0;}size_t write(const char* s,size_t n){return write(reinterpret_cast<const uint8_t*>(s),n);}
 size_t print(const char* s){return write(s,strlen(s));}size_t print(char c){return write(&c,1);}
 size_t print(int v,int base=10){char b[24];snprintf(b,sizeof b,base==16?"%X":"%d",v);return print(b);}size_t print(unsigned v,int base=10){char b[24];snprintf(b,sizeof b,base==16?"%X":"%u",v);return print(b);}
 size_t print(long v,int=10){char b[24];snprintf(b,sizeof b,"%ld",v);return print(b);}size_t print(unsigned long v,int=10){char b[24];snprintf(b,sizeof b,"%lu",v);return print(b);}
 size_t print(double v,int d=2){char b[48];snprintf(b,sizeof b,"%.*f",d,v);return print(b);}
 template<class T>size_t println(T v){const size_t n=print(v);return n+print("\r\n");}size_t println(){return print("\r\n");}
 template<class...A>int printf(const char* f,A...a){char b[400];const int n=snprintf(b,sizeof b,f,a...);print(b);return n;}
};
struct Stream:Print{virtual int available(){return 0;}virtual int read(){return -1;}virtual int peek(){return -1;}size_t readBytes(uint8_t* b,size_t n){size_t i=0;for(;i<n;++i){const int c=read();if(c<0)break;b[i]=uint8_t(c);}return i;}size_t readBytes(char* b,size_t n){return readBytes(reinterpret_cast<uint8_t*>(b),n);}virtual void flush(){}};
