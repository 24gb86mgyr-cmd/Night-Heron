#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <map>
#include <string>
#include <vector>
// NVS that lasts as long as the process.
inline std::map<std::string,std::vector<uint8_t>> simNvs;
struct Preferences{
 std::string space;
 std::string at(const char* k)const{return space+"/"+k;}
 bool begin(const char* n,bool=false){space=n;return true;}void end(){}
 size_t putBytes(const char* k,const void* p,size_t n){const auto* b=static_cast<const uint8_t*>(p);simNvs[at(k)].assign(b,b+n);return n;}
 size_t getBytesLength(const char* k){const auto i=simNvs.find(at(k));return i==simNvs.end()?0:i->second.size();}
 size_t getBytes(const char* k,void* p,size_t n){const auto i=simNvs.find(at(k));if(i==simNvs.end()||i->second.size()>n)return 0;memcpy(p,i->second.data(),i->second.size());return i->second.size();}
 bool isKey(const char* k){return simNvs.count(at(k));}bool remove(const char* k){return simNvs.erase(at(k));}
};
