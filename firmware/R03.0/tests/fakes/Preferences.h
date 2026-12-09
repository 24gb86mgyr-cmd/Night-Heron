#pragma once
#include <vector>
#include <cstddef>
#include <cstdint>
#include <cstring>
inline std::vector<unsigned char> nvs;
inline bool nvsOK=true;
struct Preferences{bool begin(const char*,bool){return nvsOK;}void end(){}size_t putBytes(const char*,const void* p,size_t n){if(!nvsOK)return 0;nvs.assign((const unsigned char*)p,(const unsigned char*)p+n);return n;}size_t getBytesLength(const char*){return nvs.size();}size_t getBytes(const char*,void* p,size_t n){if(n!=nvs.size())return 0;memcpy(p,nvs.data(),n);return n;}bool isKey(const char*){return !nvs.empty();}bool remove(const char*){nvs.clear();return true;}};
