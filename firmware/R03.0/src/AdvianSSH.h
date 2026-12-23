#pragma once
#include <atomic>
#include <cstring>
#ifdef ARDUINO_ARCH_ESP32
#include <libssh_esp32.h>
#include <libssh/libssh.h>
#include <freertos/stream_buffer.h>
#endif

// Single owner of libssh. No host, fingerprint or credential is stored in flash.
// The UI and worker transfer ownership of the fixed buffers via stage.
namespace AdvianLink {
enum Stage { Off, Dial, Verify, Password, Authenticate, Live, Closing, Failed };
static std::atomic<Stage> stage{Off};
static std::atomic<bool> cancel{false};
static char host[24]{}, user[24]{}, secret[96]{}, fingerprint[64]{};
static const char* error="";
static void wipe(char* p,size_t n){volatile char* q=p;while(n--)*q++=0;}
#ifdef ARDUINO_ARCH_ESP32
static StreamBufferHandle_t rx=nullptr,tx=nullptr;
static bool sendKeys(const char* p,size_t n){
 return stage==Live && xStreamBufferSpacesAvailable(tx)>=n && xStreamBufferSend(tx,p,n,0)==n;
}
static int receive(char* p,size_t n){return stage==Live?int(xStreamBufferReceive(rx,p,n,0)):0;}
static const char* session(ssh_session s,ssh_channel& ch){
 long limit=8;
 if(!s||ssh_options_set(s,SSH_OPTIONS_HOST,host)!=SSH_OK||
    ssh_options_set(s,SSH_OPTIONS_USER,user)!=SSH_OK||
    ssh_options_set(s,SSH_OPTIONS_TIMEOUT,&limit)!=SSH_OK)return "SSH SETUP FAILED";
 if(ssh_connect(s)!=SSH_OK)return "CONNECT FAILED";
 ssh_key key=nullptr;unsigned char* hash=nullptr;size_t size=0;
 if(ssh_get_server_publickey(s,&key)!=SSH_OK)return "NO HOST KEY";
 int rc=ssh_get_publickey_hash(key,SSH_PUBLICKEY_HASH_SHA256,&hash,&size);
 ssh_key_free(key);
 if(rc!=SSH_OK||!hash||size!=32){if(hash)ssh_clean_pubkey_hash(&hash);return "BAD HOST KEY";}
 char* fp=ssh_get_fingerprint_hash(SSH_PUBLICKEY_HASH_SHA256,hash,size);
 ssh_clean_pubkey_hash(&hash);
 if(!fp)return "NO FINGERPRINT";
 snprintf(fingerprint,sizeof fingerprint,"%s",fp);ssh_string_free_char(fp);
 if(strncmp(fingerprint,"SHA256:",7)||strlen(fingerprint)<50||strlen(fingerprint)>51)return "BAD FINGERPRINT";
 if(cancel)return "";
 stage=Verify;

 while(!cancel&&stage!=Authenticate){

  delay(20);
 }
 if(cancel)return "";
 rc=ssh_userauth_password(s,nullptr,secret);wipe(secret,sizeof secret);
 if(rc!=SSH_AUTH_SUCCESS)return "LOGIN REJECTED";
 if(cancel)return "";
 ch=ssh_channel_new(s);
 if(!ch||ssh_channel_open_session(ch)!=SSH_OK||
    ssh_channel_request_pty_size(ch,"dumb",23,5)!=SSH_OK||
    ssh_channel_request_shell(ch)!=SSH_OK)return "SHELL UNAVAILABLE";
 if(cancel)return "";
 stage=Live;
 char data[128]{};
 while(!cancel&&ssh_channel_is_open(ch)&&!ssh_channel_is_eof(ch)){
  size_t n=xStreamBufferReceive(tx,data,sizeof data,0);
  for(size_t i=0;i<n&&!cancel;){
   int wrote=ssh_channel_write(ch,data+i,n-i);
   if(wrote<=0)return "WRITE FAILED";
   i+=wrote;
  }
  size_t room=xStreamBufferSpacesAvailable(rx);
  if(room){
   int got=ssh_channel_read_nonblocking(ch,data,room<sizeof data?room:sizeof data,0);
   if(got==SSH_ERROR)return "LINK LOST";
   if(got>0)xStreamBufferSend(rx,data,got,0);
  }
  delay(10);
 }
 wipe(data,sizeof data);return "SESSION CLOSED";
}
static void worker(void*){
 static bool initialized=false;
 if(!initialized){libssh_begin();initialized=true;}
 ssh_session s=ssh_new();ssh_channel ch=nullptr;
 const char* result=session(s,ch);
 stage=Closing;
 if(ch){ssh_channel_close(ch);ssh_channel_free(ch);}
 if(s){ssh_disconnect(s);ssh_free(s);}
 wipe(secret,sizeof secret);
 error=result;stage=cancel?Off:Failed;
 vTaskDelete(nullptr);
}
static void begin(){
 if(!rx)rx=xStreamBufferCreate(2048,1);
 if(!tx)tx=xStreamBufferCreate(128,1);
 error="LOW MEMORY";cancel=false;
 if(!rx||!tx){stage=Failed;return;}
 xStreamBufferReset(rx);xStreamBufferReset(tx);stage=Dial;
 if(xTaskCreate(worker,"adv-ssh",24576,nullptr,1,nullptr)!=pdPASS)stage=Failed;
}
#else
static void begin(){stage=Dial;}
static char typed[64]{};static size_t typedN=0;static bool accept=false; // the host tests read back what was sent
static bool sendKeys(const char* p,size_t n){if(!accept||typedN+n>=sizeof typed)return false;memcpy(typed+typedN,p,n);typedN+=n;typed[typedN]=0;return true;}
static int receive(char*,size_t){return 0;}
#endif
}
