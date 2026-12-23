#include "target.h"
#include <Preferences.h>
#include <esp_random.h>
Pager::Board board;
Pager::Radio radio_driver;
Pager::Clock rtc_clock;
SensorManager sensors;
Pager::IdentityFrom identityFrom=Pager::IdentityFrom::Stored;
namespace {
class Noise:public mesh::RNG{public:void random(uint8_t* d,size_t n)override{radio_driver.entropy(d,n);for(size_t i=0;i<n;++i)d[i]^=uint8_t(esp_random());}};
}
// One radio, one name: use the identity PHOSPHOR already has, and leave a new one where PHOSPHOR will find it.
// The key is copied, never shown, logged or given to the phone.
mesh::LocalIdentity radio_new_identity(){
 uint8_t key[PRV_KEY_SIZE]{};mesh::LocalIdentity id;Preferences p;const bool open=p.begin("nh-mesh",false);const size_t size=open?p.getBytesLength("identity"):0;
 if(size==sizeof key&&p.getBytes("identity",key,sizeof key)==sizeof key&&mesh::LocalIdentity::validatePrivateKey(key)){id.readFrom(key,sizeof key);identityFrom=Pager::IdentityFrom::Phosphor;}
 else{
  Noise noise;do id=mesh::LocalIdentity(&noise);while(id.pub_key[0]==0||id.pub_key[0]==0xFF); // two first bytes MeshCore reserves
  // An unreadable identity is PHOSPHOR's to repair: never write over it.
  identityFrom=open&&!size&&id.writeTo(key,sizeof key)==sizeof key&&p.putBytes("identity",key,sizeof key)==sizeof key?Pager::IdentityFrom::New:Pager::IdentityFrom::Unsaved;
 }
 if(open)p.end();memset(key,0,sizeof key);return id;
}
