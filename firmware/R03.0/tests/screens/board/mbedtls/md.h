#pragma once
#include <cstdint>
#include <cstddef>
typedef struct{}mbedtls_md_info_t;enum{MBEDTLS_MD_SHA256};
inline const mbedtls_md_info_t* mbedtls_md_info_from_type(int){static mbedtls_md_info_t i;return &i;}
inline int mbedtls_md_hmac(const mbedtls_md_info_t*,const unsigned char*,size_t,const unsigned char*,size_t,unsigned char* o){for(int i=0;i<32;++i)o[i]=0;return 0;}
inline int mbedtls_md(const mbedtls_md_info_t*,const unsigned char*,size_t,unsigned char* o){for(int i=0;i<32;++i)o[i]=(unsigned char)(i*7);return 0;}
