#pragma once
#include "AdvUplink.h"
#include <mbedtls/ssl.h>
#include <mbedtls/ctr_drbg.h>
#include <mbedtls/entropy.h>
namespace NHAdv {
// TCP callbacks supplied by existing ADV Wi-Fi connection; negative on EOF/error.
struct Socket {virtual ~Socket()=default;virtual int send(const unsigned char*,size_t)=0;virtual int recv(unsigned char*,size_t)=0;virtual void close()=0;virtual bool live()const=0;};
class TlsPsk final:public Channel {
 Socket& socket_;mbedtls_ssl_context ssl_;mbedtls_ssl_config config_;
 mbedtls_ctr_drbg_context drbg_;mbedtls_entropy_context entropy_;
 bool ready_=false;bool initialized_=false;
 static int tx(void*,const unsigned char*,size_t);
 static int rx(void*,unsigned char*,size_t);
public:
 explicit TlsPsk(Socket& socket);
 ~TlsPsk() override;
 // PSK and identity are supplied from protected local provisioning, never literals.
 bool connect(const unsigned char* key,size_t key_len,const unsigned char* identity,size_t identity_len);
 bool authenticated()const override{return ready_&&socket_.live();}
 int read(uint8_t* out,size_t cap)override;
 bool write_all(const uint8_t* data,size_t len)override;
 void close()override;
};
}
