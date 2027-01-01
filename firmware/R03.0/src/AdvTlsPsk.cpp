#if __has_include("UplinkLocal.h")
#include "AdvTlsPsk.h"
#include <mbedtls/error.h>
#include <cstring>
#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#if !defined(MBEDTLS_KEY_EXCHANGE_PSK_ENABLED) || !defined(MBEDTLS_SSL_PROTO_TLS1_2) || !defined(MBEDTLS_SSL_CLI_C) || !defined(MBEDTLS_GCM_C)
#error "A1 requires TLS 1.2 PSK client and AES-GCM"
#endif
namespace NHAdv {
static const int suites[]={MBEDTLS_TLS_PSK_WITH_AES_128_GCM_SHA256,0};
int TlsPsk::tx(void*ctx,const unsigned char*b,size_t n){return static_cast<TlsPsk*>(ctx)->socket_.send(b,n);}
int TlsPsk::rx(void*ctx,unsigned char*b,size_t n){return static_cast<TlsPsk*>(ctx)->socket_.recv(b,n);}
TlsPsk::TlsPsk(Socket&s):socket_(s){mbedtls_ssl_init(&ssl_);mbedtls_ssl_config_init(&config_);mbedtls_ctr_drbg_init(&drbg_);mbedtls_entropy_init(&entropy_);initialized_=true;}
TlsPsk::~TlsPsk(){close();if(initialized_){mbedtls_ssl_free(&ssl_);mbedtls_ssl_config_free(&config_);mbedtls_ctr_drbg_free(&drbg_);mbedtls_entropy_free(&entropy_);}}
void TlsPsk::close(){ready_=false;socket_.close();}
bool TlsPsk::connect(const unsigned char*key,size_t key_len,const unsigned char*identity,size_t identity_len){
 ready_=false;
 if(!key||key_len!=32||!identity||!identity_len||identity_len>64)return false;
 // No fallback ciphers, TLS 1.2 only; no peer identity from comparison digits.
 const unsigned char personalization[]="NH-ADV-UPLINK-R03";
 if(mbedtls_ctr_drbg_seed(&drbg_,mbedtls_entropy_func,&entropy_,personalization,sizeof(personalization)-1)!=0)return false;
 if(mbedtls_ssl_config_defaults(&config_,MBEDTLS_SSL_IS_CLIENT,MBEDTLS_SSL_TRANSPORT_STREAM,MBEDTLS_SSL_PRESET_DEFAULT)!=0)return false;
 mbedtls_ssl_conf_rng(&config_,mbedtls_ctr_drbg_random,&drbg_);
 mbedtls_ssl_conf_min_tls_version(&config_,MBEDTLS_SSL_VERSION_TLS1_2);
 mbedtls_ssl_conf_max_tls_version(&config_,MBEDTLS_SSL_VERSION_TLS1_2);
 mbedtls_ssl_conf_ciphersuites(&config_,suites);
#ifdef MBEDTLS_SSL_RENEGOTIATION
 mbedtls_ssl_conf_renegotiation(&config_,MBEDTLS_SSL_RENEGOTIATION_DISABLED);
#endif
 if(mbedtls_ssl_conf_psk(&config_,key,key_len,identity,identity_len)!=0)return false;
 if(mbedtls_ssl_setup(&ssl_,&config_)!=0)return false;
 mbedtls_ssl_set_bio(&ssl_,this,tx,rx,nullptr);
 // Bounded handshake: fail fast instead of holding the key path. Authentication
 // is unchanged; only the wait for an unresponsive peer is shorter.
 const uint32_t started=millis();
 while(socket_.live()&&uint32_t(millis()-started)<6000){
  const int ret=mbedtls_ssl_handshake(&ssl_);
  if(!ret){ready_=socket_.live();return ready_;}
  if(ret!=MBEDTLS_ERR_SSL_WANT_READ&&ret!=MBEDTLS_ERR_SSL_WANT_WRITE)break;
  vTaskDelay(1);
 }
 close();return false;
}
int TlsPsk::read(uint8_t*out,size_t cap){
 if(!authenticated()||!out||!cap)return -1;
 int n=mbedtls_ssl_read(&ssl_,out,cap);
 if(n==MBEDTLS_ERR_SSL_WANT_READ||n==MBEDTLS_ERR_SSL_WANT_WRITE)return 0;
 if(n<=0){close();return -1;}
 return n;
}
bool TlsPsk::write_all(const uint8_t*data,size_t len){
 if(!authenticated()||!data||len!=NHLink::RecordSize)return false;
 size_t done=0;const uint32_t started=millis();
 while(done<len&&socket_.live()&&uint32_t(millis()-started)<2000){int n=mbedtls_ssl_write(&ssl_,data+done,len-done);
  if(n==MBEDTLS_ERR_SSL_WANT_READ||n==MBEDTLS_ERR_SSL_WANT_WRITE){vTaskDelay(1);continue;}
  if(n<=0){close();return false;}done+=size_t(n);
 }
 if(done!=len||!socket_.live()){close();return false;}return true;
}
}
#endif
