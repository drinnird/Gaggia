// Compile-only target HMAC and credential-verification fixture. Never started
// by setup/loop. No RF startup, HTTP endpoint, storage or actuator authority.
#include <mbedtls/md.h>
#include <esp_system.h>
#include <esp_wifi.h>
#include "../../target/HttpRequestFrame.h"
namespace gaggia::target { void pollProfileService(); WebSessions& profileWebSessionsForLocalAuth(); HeaderAuthenticatedProfileApi& profileHeadersForTransport(); }
namespace {
class EspHmac {
public:
    EspHmac(){mbedtls_md_init(&ctx_);}~EspHmac(){end();}
    EspHmac(const EspHmac&)=delete;EspHmac& operator=(const EspHmac&)=delete;
    bool begin(const uint8_t* key,size_t n){end();const auto* info=mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);if(!info||mbedtls_md_setup(&ctx_,info,1)!=0||mbedtls_md_hmac_starts(&ctx_,key,n)!=0){end();return false;}ready_=true;return true;}
    bool sign(const uint8_t* data,size_t n,uint8_t* out){return ready_&&mbedtls_md_hmac_reset(&ctx_)==0&&mbedtls_md_hmac_update(&ctx_,data,n)==0&&mbedtls_md_hmac_finish(&ctx_,out)==0;}
    void end(){mbedtls_md_free(&ctx_);mbedtls_md_init(&ctx_);ready_=false;}
private:mbedtls_md_context_t ctx_{};bool ready_=false;
};
// Requires an associated station and a future Wi-Fi lifecycle owner that
// prevents RF shutdown while generating tokens. Never falls back to the
// unqualified boot RNG or enables an ADC entropy source during operation.
bool associatedEntropy(void*,uint8_t* out,size_t n){wifi_ap_record_t ap{};if(!out||!n||esp_wifi_sta_get_ap_info(&ap)!=ESP_OK)return false;esp_fill_random(out,n);return true;}
using namespace gaggia::target;
// No default password or preinstalled verifier. Same authority as profile API.
LocalPasswordProvision<EspHmac> provision;
OwnerLogin<EspHmac>& localOwnerLogin(){static OwnerLogin<EspHmac> instance(profileWebSessionsForLocalAuth(),{"gaggia.local","https://gaggia.local",60000000,30000000,5});return instance;}
}
// Trusted local single-owner enrollment bridge. Not a web API.
namespace gaggia::target {
bool enrollmentBeginKdf(std::string_view password){return provision.begin(password,PasswordRecord::MinRounds,associatedEntropy,nullptr);}
PasswordWork enrollmentStepKdf(){return provision.step(PasswordJob<EspHmac>::MaxSlice);}
bool enrollmentInstallKdf(){PasswordRecord record{};const bool ok=provision.take(record)&&localOwnerLogin().installLocal(record)&&localOwnerLogin().ready();wipePasswordBytes(record.digest);wipePasswordBytes(record.salt);return ok;}
bool enrollmentInstallStoredVerifier(const PasswordRecord& verifier){return localOwnerLogin().installLocal(verifier)&&localOwnerLogin().ready();}
void enrollmentClearLogin(){provision.cancel();localOwnerLogin().clear();}
}
extern "C" __attribute__((noinline)) unsigned gaggia_password_link_check(unsigned op,uint64_t now,bool tls,std::string_view authority,std::string_view origin,std::string_view password,uint32_t& ticket,gaggia::target::PasswordRecord& record,gaggia::target::PasswordImage& image,gaggia::target::WebCredentials& credentials){
    using namespace gaggia::target;
    auto& ownerLogin=localOwnerLogin();
    switch(op){
    case 0:return provision.begin(password,PasswordRecord::MinRounds,associatedEntropy,nullptr)?202:503;
    case 1:return unsigned(provision.step(PasswordJob<EspHmac>::MaxSlice));
    case 2:return provision.take(record)&&encodePasswordRecord(record,image)?200:503;
    case 3:return decodePasswordRecord(image.data(),image.size(),record)&&ownerLogin.installLocal(record)?204:400;
    case 4:{auto r=ownerLogin.start(tls,authority,origin,password,now);ticket=r.ticket;return r.status;}
    case 5:return ownerLogin.poll(ticket,now,PasswordJob<EspHmac>::MaxSlice,associatedEntropy,nullptr,credentials);
    case 6:return ownerLogin.cancel(ticket)?204:404;
    case 7:ownerLogin.clear();provision.cancel();return 204;
    default:return 400;
    }
}

// Never invoked by setup/loop. The future connection owner must hold the
// frame, input buffer and internal ticket and close after one response.
extern "C" __attribute__((noinline)) unsigned gaggia_http_frame_link_check(gaggia::target::HttpRequestFrame& frame,const char* bytes,size_t n,bool verifiedTls,uint64_t now,uint32_t& ticket,char* output,size_t capacity,size_t& written){
    using namespace gaggia::target;written=0;ticket=0;const auto r=frame.advance(bytes,n);if(r.state==FrameState::Rejected)return r.status;if(r.state==FrameState::NeedMore)return 100;
    FramedRequest request{};if(!frame.take(request))return 400;
    if(request.path=="/api/v1/login"){auto result=startFramedLogin(localOwnerLogin(),verifiedTls,request,now);ticket=result.ticket;return result.status;}
    auto result=handleFramedProfile(profileHeadersForTransport(),verifiedTls,request,now,output,capacity);written=result.length;return result.status;
}

#include "../../target/WebConnection.h"
extern "C" __attribute__((noinline)) unsigned gaggia_web_connection_link_check(gaggia::target::WebConnection<EspHmac>& connection,unsigned op,uint64_t now,bool tls,std::string_view bytes,size_t& count){
    switch(op){
    case 0:return connection.begin(tls,now)?1:0;
    case 1:return connection.receive(bytes,now)?1:0;
    case 2:connection.poll(now);return unsigned(connection.state());
    case 3:count=connection.outgoing(now).size();return unsigned(connection.state());
    case 4:return connection.acknowledge(count,now)?1:0;
    case 5:connection.disconnect();return 1;
    default:return 0;
    }
}

#include <mbedtls/ssl.h>
#include "../../target/WebTransportPump.h"
namespace {
struct EspEstablishedTlsIo {
    mbedtls_ssl_context& ssl;
    static gaggia::target::TransportIo result(int n){
        using namespace gaggia::target;
        if(n>0)return {TransportIoState::Progress,size_t(n)};
        if(n==MBEDTLS_ERR_SSL_WANT_READ||n==MBEDTLS_ERR_SSL_WANT_WRITE)return {TransportIoState::Wait,0};
        if(n==0||n==MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY)return {TransportIoState::End,0};
        return {TransportIoState::Error,0};
    }
    gaggia::target::TransportIo read(char* p,size_t n){return result(mbedtls_ssl_read(&ssl,reinterpret_cast<unsigned char*>(p),n));}
    gaggia::target::TransportIo write(const char* p,size_t n){return result(mbedtls_ssl_write(&ssl,reinterpret_cast<const unsigned char*>(p),n));}
};
}
// The caller owns an established, configured nonblocking TLS context. This
// fixture is linked only; it does not establish TLS, open sockets or run I/O.
extern "C" __attribute__((noinline)) bool gaggia_tls_io_link_check(gaggia::target::WebTransportPump<gaggia::target::WebConnection<EspHmac>,EspEstablishedTlsIo>& pump,unsigned op,bool established,uint64_t now){
    if(op==0)return pump.begin(established,now);
    if(op==1)return pump.step(now);
    pump.abort();return false;
}

#include "esp_https_endpoint.h"
#if defined(GAGGIA_OPERATIONAL_HTTP)
#include <cstdio>
namespace gaggia::target {bool operationalInterfaceOnly();}
#endif
#include <new>
namespace {
struct EspHttpsFixture {
    EspHttpsEndpoint endpoint{associatedEntropy,nullptr};
    WebConnection<EspHmac> connection{localOwnerLogin(),profileWebSessionsForLocalAuth(),profileHeadersForTransport(),{5000000,30000000,5000000},associatedEntropy,nullptr};
    WebTransportPump<WebConnection<EspHmac>,EspHttpsEndpoint> pump{connection,endpoint};
#if defined(GAGGIA_OPERATIONAL_HTTP)
    HttpsLifecycle<decltype(pump),EspHttpsEndpoint,true> service
#else
    HttpsLifecycle<decltype(pump),EspHttpsEndpoint> service
#endif
    {pump,endpoint,{5000000,1000000,100000}};
};
}
// Inert link anchor, not a running HTTPS server. One service owner, caller
// provides local DER credentials and explicit link permission. No RF startup.
extern "C" __attribute__((noinline)) unsigned gaggia_https_listener_link_check(unsigned op,uint64_t now,bool permitted,const uint8_t* cert,size_t certLen,const uint8_t* key,size_t keyLen){
    static EspHttpsFixture* fixture=nullptr;
    if(op==5)return fixture==nullptr; // exclusive local enrollment admission
    if(op==0){if(fixture||!permitted)return 0;auto* f=new(std::nothrow) EspHttpsFixture;if(!f)return 0;if(!f->endpoint.configure(cert,certLen,key,keyLen)){delete f;return 0;}fixture=f;return 1;}
    if(!fixture)return 0;
#if defined(GAGGIA_OPERATIONAL_HTTP)
    const bool loginReady=true; // existing same-origin passwordless HTTP transport
#else
    const bool loginReady=localOwnerLogin().ready();
#endif
    if(op==1){const bool started=fixture->service.start(now,permitted&&loginReady&&fixture->endpoint.linkReady());
#if defined(GAGGIA_OPERATIONAL_HTTP)
        if(started){const auto ip=fixture->endpoint.localHttpAddress();profileWebSessionsForLocalAuth().setLocalHttpAddress(ip);fixture->connection.setInterfaceOnly(operationalInterfaceOnly());std::printf("URL=http://%.*s\n",int(ip.size()),ip.data());}
#endif
        return started;}

    if(op==2){const bool active=fixture->service.step(now,permitted&&loginReady&&fixture->endpoint.linkReady());if(!active)profileWebSessionsForLocalAuth().revokeAll();return active;}
    if(op==3){delete fixture;fixture=nullptr;profileWebSessionsForLocalAuth().revokeAll();return 1;}
    if(op==4){fixture->service.stop();profileWebSessionsForLocalAuth().revokeAll();return 1;}
    return 0;
}
