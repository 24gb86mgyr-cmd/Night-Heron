#include "../src/FourCast2.h"
#include <cassert>
#include <cstdio>
#include <string>
using namespace NHWeather;
int main(){
 const char* body="4C2 Z=02129 G=BOX/71,91 L=South_Boston,MA A=720 U=C S=FRESH\nN 3|NW 12 mph|Partly Cloudy\nH 16|2|-1|NW\nD Tue|5|-2|10|Cloudy\nQ UNKNOWN|-1|-1\nE\n";
 View v;assert(v.parse(body,strlen(body),100));assert(v.valid&&v.temp==3&&v.h[0].pop==-1&&v.d[0].lo==-2&&!v.hasAlerts);
 assert(v.ageSeconds(1100)==721);
 std::string bad(body);bad.replace(bad.find("H 16"),4,"H 99");assert(!v.parse(bad.c_str(),bad.size(),100));assert(v.valid&&v.temp==3);
 bad=body;bad+="X\n";assert(!v.parse(bad.c_str(),bad.size(),100));
 bad=body;bad.pop_back();assert(!v.parse(bad.c_str(),bad.size(),100));
 bad=body;bad.replace(bad.find("A=720"),5,"A=999999999999999");assert(!v.parse(bad.c_str(),bad.size(),100));
 char hdr[100];snprintf(hdr,sizeof hdr,"HTTP/1.0 200 OK\r\nContent-Length: %zu\r\n\r\n",strlen(body));
 HttpFrame f;assert(f.push(hdr,10)&&!f.done);assert(f.push(hdr+10,strlen(hdr)-10));assert(f.push(body,strlen(body))&&f.done);
 assert(!strcmp(f.body(),body));
 HttpFrame duplicate;const char* d="HTTP/1.0 200 OK\r\nContent-Length: 1\r\nContent-Length: 2\r\n\r\n";assert(!duplicate.push(d,strlen(d)));
 HttpFrame denied;const char* e="HTTP/1.0 503 Error\r\nContent-Length: 1\r\n\r\n";assert(!denied.push(e,strlen(e)));
 puts("PASS 4C2 strict record, transactional cache and HTTP bounds");
}
