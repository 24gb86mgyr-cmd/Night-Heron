// Host reference only: real TLS over an in-process Unix socketpair; shared
// codec and session gate, simulated consent/editor. No board/network access.
#include "../LinkWire.h"
#include "../LinkSession.h"
#include <openssl/ssl.h>
#include <openssl/rand.h>
#include <openssl/crypto.h>
#include <sys/socket.h>
#include <unistd.h>
#include <signal.h>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

using namespace NHLink;
static unsigned char testKey[32]{};
static bool wrongKey=false;
static constexpr char identity[]="NH-UPLINK-TEST";
static constexpr uint64_t session=0x3141592653589793ULL;
static constexpr uint32_t comparison=123456; // synthetic fixture only

static unsigned serverPsk(SSL*,const char *peer,unsigned char *out,unsigned max) {
    if(!peer || strcmp(peer,identity) || max<sizeof testKey) return 0;
    memcpy(out,testKey,sizeof testKey);
    return sizeof testKey;
}
static unsigned clientPsk(SSL*,const char*,char *name,unsigned cap,unsigned char *out,unsigned max) {
    if(cap<sizeof identity||max<sizeof testKey) return 0;
    memcpy(name,identity,sizeof identity);
    memcpy(out,testKey,sizeof testKey);
    if(wrongKey) out[0]^=1;
    return sizeof testKey;
}
static SSL_CTX *context(bool server) {
    SSL_CTX *ctx=SSL_CTX_new(server?TLS_server_method():TLS_client_method());
    assert(ctx);
    assert(SSL_CTX_set_min_proto_version(ctx,TLS1_2_VERSION)==1);
    assert(SSL_CTX_set_max_proto_version(ctx,TLS1_2_VERSION)==1);
    assert(SSL_CTX_set_cipher_list(ctx,"PSK-AES128-GCM-SHA256")==1);
    if(server) SSL_CTX_set_psk_server_callback(ctx,serverPsk);
    else SSL_CTX_set_psk_client_callback(ctx,clientPsk);
    return ctx;
}
static void sendRecord(SSL *ssl,const Record &r) {
    uint8_t bytes[RecordSize]{};
    assert(encodeRecord(r,bytes,sizeof bytes));
    // Deliberately segment one record across several TLS writes.
    size_t used=0;
    for(size_t n : {size_t(2),size_t(5),RecordSize-7}) {
        size_t sent=0;
        while(sent<n) {
            int rc=SSL_write(ssl,bytes+used+sent,int(n-sent));
            assert(rc>0);sent+=size_t(rc);
        }
        used+=n;
    }
}
static Record readRecord(SSL *ssl,RecordReader &reader) {
    Record r{};
    // One byte reads deliberately stress partial stream framing.
    for(size_t i=0;i<RecordSize;++i) {
        uint8_t b=0;assert(SSL_read(ssl,&b,1)==1);
        assert(reader.push(b,r)==(i+1==RecordSize?RecordRead::Complete:RecordRead::Incomplete));
    }
    return r;
}
static void timeoutSocket(int fd) {
    timeval timeout{3,0};
    assert(setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&timeout,sizeof timeout)==0);
    assert(setsockopt(fd,SOL_SOCKET,SO_SNDTIMEO,&timeout,sizeof timeout)==0);
}
enum class Case { Happy, MissingKey, WrongKey };
static void run(Case scenario) {
    wrongKey=scenario==Case::WrongKey;
    assert(RAND_bytes(testKey,sizeof testKey)==1);
    int fd[2];assert(socketpair(AF_UNIX,SOCK_STREAM,0,fd)==0);
    timeoutSocket(fd[0]);timeoutSocket(fd[1]);
    SSL_CTX *serverCtx=context(true),*clientCtx=context(false);
    std::vector<std::string> executed;
    bool rejected=false;
    std::thread server([&] {
        SSL *ssl=SSL_new(serverCtx);assert(ssl && SSL_set_fd(ssl,fd[0])==1);
        const int result=SSL_accept(ssl);
        if(scenario==Case::WrongKey) {
            assert(result!=1);rejected=true;
            SSL_free(ssl);close(fd[0]);return;
        }
        assert(result==1 && SSL_version(ssl)==TLS1_2_VERSION);
        assert(!strcmp(SSL_get_cipher_name(ssl),"PSK-AES128-GCM-SHA256"));
        InputSession<> gate;
        assert(gate.offer(session,0));
        sendRecord(ssl,{RecordKind::Offer,session,comparison,{}});
        // Host simulation of the local physical approval, not a real P4.
        assert(gate.approve(session,true,1));
        sendRecord(ssl,{RecordKind::Ready,session,0,{}});
        RecordReader reader;
        std::string draft;
        const unsigned count=scenario==Case::Happy?5:2;
        for(unsigned i=0;i<count;++i) {
            auto r=readRecord(ssl,reader);
            assert(r.session==session && r.kind==RecordKind::Input && from(r.kind,Sender::ADV));
            uint8_t wire[WireSize]{};
            assert(encode(r.event,wire,sizeof wire));
            const auto status=gate.receive(session,wire,sizeof wire,i+2);
            if(status==InputResult::Ended) {
                draft.clear();
                assert(gate.state()==SessionState::Cleanup && gate.acknowledgeCleanup());
                rejected=true;break;
            }
            assert(status==InputResult::Accepted);
            Event e{};
            while(gate.take(e,i+2)) {
                if(e.kind==Kind::Text) draft+=char(e.text);
                else if(e.kind==Kind::Enter) {executed.push_back(draft);draft.clear();}
                else assert(false);
            }
        }
        sendRecord(ssl,{RecordKind::End,session,0,{}});
        gate.disconnect(session);
        SSL_shutdown(ssl);SSL_free(ssl);close(fd[0]);
    });
    SSL *ssl=SSL_new(clientCtx);assert(ssl && SSL_set_fd(ssl,fd[1])==1);
    const int result=SSL_connect(ssl);
    if(scenario==Case::WrongKey) {
        assert(result!=1);
        SSL_free(ssl);close(fd[1]);server.join();
        assert(rejected && executed.empty());
    } else {
        assert(result==1 && SSL_version(ssl)==TLS1_2_VERSION);
        RecordReader reader;
        const auto offer=readRecord(ssl,reader);
        assert(offer.kind==RecordKind::Offer && offer.session==session && offer.comparison==comparison);
        const auto ready=readRecord(ssl,reader);
        assert(ready.kind==RecordKind::Ready && ready.session==offer.session);
        if(scenario==Case::Happy) {
            uint32_t seq=0;
            for(char c:std::string("HELP"))
                sendRecord(ssl,{RecordKind::Input,session,0,{Kind::Text,++seq,uint8_t(c)}});
            sendRecord(ssl,{RecordKind::Input,session,0,{Kind::Enter,++seq,0}});
        } else {
            sendRecord(ssl,{RecordKind::Input,session,0,{Kind::Text,1,'H'}});
            sendRecord(ssl,{RecordKind::Input,session,0,{Kind::Enter,3,0}});
        }
        const auto end=readRecord(ssl,reader);
        assert(end.kind==RecordKind::End&&end.session==session);
        SSL_shutdown(ssl);SSL_free(ssl);close(fd[1]);server.join();
        if(scenario==Case::Happy) assert(!rejected && executed==std::vector<std::string>{"HELP"});
        else assert(rejected && executed.empty());
    }
    SSL_CTX_free(clientCtx);SSL_CTX_free(serverCtx);
    OPENSSL_cleanse(testKey,sizeof testKey);
}
int main() {
    signal(SIGPIPE,SIG_IGN);
    run(Case::Happy);
    run(Case::MissingKey);
    run(Case::WrongKey);
    puts("link_tls_host: 3 scenarios PASS (real TLS 1.2; HELP once, gap rejected, wrong PSK rejected)");
}
