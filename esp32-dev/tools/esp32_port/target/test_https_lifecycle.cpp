#include "WebTestFixtures.h"
#include "HttpsLifecycle.h"
#include <openssl/ssl.h>
#include <openssl/err.h>
#include <memory>
using Conn=WebConnection<HostHmac>;
struct FakeEndpoint {
    bool opened=false,peer=false,canListen=true,canAccept=true;unsigned calls=0,drops=0;HandshakeState hs=HandshakeState::Wait,close=HandshakeState::Wait;AcceptState admission=AcceptState::Accepted;
    bool listen(){++calls;return opened=canListen;}
    AcceptState accept(){++calls;assert(opened&&!peer);if(admission==AcceptState::Accepted&&canAccept)peer=true;return canAccept?admission:AcceptState::Wait;}
    HandshakeState handshake(){++calls;assert(peer);return hs;}
    HandshakeState closeNotify(){++calls;assert(peer);return close;}
    void drop(){++drops;peer=false;}void shutdown(){drop();opened=false;}
};
struct FakePump {
    bool started=false,allow=true,keep=true,clean=false;unsigned calls=0;
    bool begin(bool tls,uint64_t){++calls;assert(tls);return started=allow;}
    bool step(uint64_t){++calls;assert(started);return keep;}
    bool completed()const{return clean;}void abort(){started=false;}
};
static void lifecycleTests(){
    FakeEndpoint e;FakePump p;HttpsLifecycle<FakePump,FakeEndpoint> l(p,e,{10,5,3});
    assert(!l.start(1,false));e.canListen=false;assert(!l.start(1,true));assert(!e.opened);e.canListen=true;assert(l.start(1,true));assert(!l.start(1,true));
    assert(l.step(2,true)&&l.state()==HttpsState::Handshake);assert(l.step(11,true));assert(l.step(12,true)&&l.state()==HttpsState::Listening&&l.stats().timeouts==1);assert(!p.started&&!e.peer);
    auto calls=e.calls;assert(l.step(14,true)&&e.calls==calls);assert(l.step(15,true)&&e.peer);e.hs=HandshakeState::Error;assert(l.step(16,true)&&!e.peer);assert(l.stats().failed==2);
    assert(l.step(19,true));e.hs=HandshakeState::Established;assert(l.step(20,true)&&p.started);p.keep=false;p.clean=true;assert(l.step(21,true)&&l.state()==HttpsState::Closing);assert(l.step(25,true));assert(l.step(26,true)&&l.stats().timeouts==2);
    assert(l.step(29,true));assert(l.step(30,true));assert(l.step(31,true));e.close=HandshakeState::Established;assert(l.step(32,true)&&l.stats().completed==1);assert(!e.peer&&!p.started);
    assert(l.step(35,true));assert(l.step(36,true));p.clean=false;assert(l.step(37,true)&&l.state()==HttpsState::Listening);assert(l.stats().completed==1);
    assert(l.step(40,true));assert(!l.step(41,false)&&!e.opened&&!e.peer);assert(!l.start(39,true));assert(l.start(42,true));assert(!l.step(41,true));assert(!e.opened);
    assert(l.start(43,true));e.admission=AcceptState::Error;assert(!l.step(44,true)&&!e.opened);
    // Deterministic repeated malformed/timeout connections, no leaked owner.
    assert(l.start(45,true));e.admission=AcceptState::Accepted;e.hs=HandshakeState::Error;
    uint64_t now=46;for(unsigned i=0;i<1000;++i){assert(l.step(now,true)&&e.peer);assert(l.step(now+1,true)&&!e.peer&&!p.started);now+=4;}
    l.stop();assert(!e.opened&&!e.peer&&!p.started);std::cout<<"1000 repeated handshake failures plus admission, deadline, cooldown, clean close, failed close, link loss and clock regression passed.\n";
}
struct SslEndpoint {
    SSL_CTX* serverCtx;SSL_CTX* clientCtx;SSL* server=nullptr;SSL* client=nullptr;BIO* serverBio=nullptr;bool opened=false,offered=false,validHost=true;
    SslEndpoint(SSL_CTX* s,SSL_CTX* c):serverCtx(s),clientCtx(c){}
    ~SslEndpoint(){shutdown();}
    bool listen(){opened=true;return true;}
    AcceptState accept(){if(!opened||server)return AcceptState::Error;if(!offered)return AcceptState::Wait;offered=false;
        server=SSL_new(serverCtx);client=SSL_new(clientCtx);assert(server&&client);BIO *a=nullptr,*b=nullptr;assert(BIO_new_bio_pair(&a,512,&b,512)==1);
        assert(BIO_up_ref(a)==1);serverBio=a;SSL_set_bio(server,a,a);SSL_set_bio(client,b,b);SSL_set_accept_state(server);SSL_set_connect_state(client);assert(SSL_set1_host(client,validHost?"gaggia.local":"wrong.local")==1);return AcceptState::Accepted;}
    static bool wait(SSL* ssl,int r){auto e=SSL_get_error(ssl,r);return e==SSL_ERROR_WANT_READ||e==SSL_ERROR_WANT_WRITE;}
    HandshakeState handshake(){ERR_clear_error();int r=SSL_do_handshake(server);return r==1?HandshakeState::Established:wait(server,r)?HandshakeState::Wait:HandshakeState::Error;}
    TransportIo read(char* p,size_t n){ERR_clear_error();int r=SSL_read(server,p,int(n));return r>0?TransportIo{TransportIoState::Progress,size_t(r)}:wait(server,r)?TransportIo{TransportIoState::Wait,0}:TransportIo{};}
    TransportIo write(const char* p,size_t n){ERR_clear_error();int r=SSL_write(server,p,int(n));return r>0?TransportIo{TransportIoState::Progress,size_t(r)}:wait(server,r)?TransportIo{TransportIoState::Wait,0}:TransportIo{};}
    HandshakeState closeNotify(){ERR_clear_error();const int r=SSL_shutdown(server);return r>=0?HandshakeState::Established:wait(server,r)?HandshakeState::Wait:HandshakeState::Error;}
    // Keep client for final buffered read; separate ownership in test only.
    void drop(){if(server)SSL_free(server);server=nullptr;}
    void shutdown(){drop();if(client)SSL_free(client);client=nullptr;if(serverBio)BIO_free(serverBio);serverBio=nullptr;opened=false;}
    void prepare(bool host=true){assert(!server);if(client)SSL_free(client);client=nullptr;if(serverBio)BIO_free(serverBio);serverBio=nullptr;validHost=host;offered=true;}
};
static SharedTrace<32> monitorTrace;
static LiveTelemetry monitorLive;
static bool monitorSnapshot(LiveTelemetry& v){v=monitorLive;return true;}
static bool monitorSummary(TraceSummary& s){return monitorTrace.summary(s);}
static TraceRead monitorPage(uint64_t id,uint64_t ordinal,TracePage& p){return monitorTrace.page(id,ordinal,p);}
static void realTls(const char* cert,const char* key){
    monitorLive.committed=true;monitorLive.shotId=1;monitorLive.shotRunning=true;monitorLive.shotEnd=ShotEnd::Running;monitorLive.view.mode=MachineMode::Brew;monitorLive.pressure={9,0,true};monitorLive.pressureAge=500000;assert(monitorTrace.consume(0,monitorLive));
    using Ctx=std::unique_ptr<SSL_CTX,decltype(&SSL_CTX_free)>;Ctx s(SSL_CTX_new(TLS_server_method()),SSL_CTX_free),c(SSL_CTX_new(TLS_client_method()),SSL_CTX_free);assert(s&&c);
    for(auto* ctx:{s.get(),c.get()}){assert(SSL_CTX_set_min_proto_version(ctx,TLS1_2_VERSION)==1);assert(SSL_CTX_set_max_proto_version(ctx,TLS1_2_VERSION)==1);assert(SSL_CTX_set_cipher_list(ctx,"ECDHE-ECDSA-AES128-GCM-SHA256")==1);}
    assert(SSL_CTX_use_certificate_file(s.get(),cert,SSL_FILETYPE_PEM)==1);assert(SSL_CTX_use_PrivateKey_file(s.get(),key,SSL_FILETYPE_PEM)==1);assert(SSL_CTX_check_private_key(s.get())==1);assert(SSL_CTX_load_verify_locations(c.get(),cert,nullptr)==1);SSL_CTX_set_verify(c.get(),SSL_VERIFY_PEER,nullptr);
    Entropy entropy;PasswordRecord record{PasswordRecord::Version,rounds,{},{}};assert(Entropy::read(&entropy,record.salt.data(),record.salt.size()));record.digest=reference(password,record.salt,rounds);
    WebSessions sessions(sessionPolicy);OwnerLogin<HostHmac> login(sessions,loginPolicy);assert(!login.ready());assert(login.installLocal(record)&&login.ready());const PhaseLimits limits{12,12,100,200,180000};ProfileLibrary bank(limits);ProfileSelection sel;ProfileApi api(bank,sel,limits,{100,1000000});MonitorApi monitor({monitorSnapshot,monitorSummary,monitorPage});AuthenticatedProfileApi auth(sessions,api,&monitor);HeaderAuthenticatedProfileApi headers(auth);Conn connection(login,sessions,headers,{1000000,30000000,1000000},Entropy::read,&entropy);
    SslEndpoint endpoint(s.get(),c.get());WebTransportPump<Conn,SslEndpoint> pump(connection,endpoint);HttpsLifecycle<decltype(pump),SslEndpoint> service(pump,endpoint,{1000000,1000000,10});uint64_t now=1;assert(service.start(now,true));
    auto exchange=[&](const std::string& req){now+=20;endpoint.prepare();assert(service.step(now,true));bool handshake=false,sent=false,closed=false;std::string response;
        for(unsigned i=0;i<20000;++i){++now;if(!handshake){ERR_clear_error();int r=SSL_do_handshake(endpoint.client);if(r==1){handshake=true;assert(SSL_get_verify_result(endpoint.client)==X509_V_OK);assert(std::string(SSL_get_version(endpoint.client))=="TLSv1.2");}else {if(!SslEndpoint::wait(endpoint.client,r)){std::cerr<<"client error "<<SSL_get_error(endpoint.client,r)<<" verify "<<SSL_get_verify_result(endpoint.client)<<" state "<<unsigned(service.state())<<"\n";ERR_print_errors_fp(stderr);assert(false);}}}
            if(handshake&&!sent){ERR_clear_error();int r=SSL_write(endpoint.client,req.data(),int(req.size()));if(r>0){assert(size_t(r)==req.size());sent=true;}else {if(!SslEndpoint::wait(endpoint.client,r)){std::cerr<<"client error "<<SSL_get_error(endpoint.client,r)<<" verify "<<SSL_get_verify_result(endpoint.client)<<" state "<<unsigned(service.state())<<"\n";ERR_print_errors_fp(stderr);assert(false);}}}
            if(sent&&!closed){char buf[137];ERR_clear_error();int r=SSL_read(endpoint.client,buf,sizeof(buf));if(r>0)response.append(buf,size_t(r));else if(SSL_get_error(endpoint.client,r)==SSL_ERROR_ZERO_RETURN)closed=true;else {if(!SslEndpoint::wait(endpoint.client,r)){std::cerr<<"client error "<<SSL_get_error(endpoint.client,r)<<" verify "<<SSL_get_verify_result(endpoint.client)<<" state "<<unsigned(service.state())<<"\n";ERR_print_errors_fp(stderr);assert(false);}}}
            assert(service.step(now,true));if(closed&&service.state()==HttpsState::Listening)break;
        }assert(handshake&&sent&&closed&&service.state()==HttpsState::Listening);return response;};
    auto noauth=exchange(wire("GET","/api/v1/catalog",""));assert(noauth.find("HTTP/1.1 401 ")==0);
    auto noMonitor=exchange(wire("GET","/api/v1/telemetry",""));assert(noMonitor.find("HTTP/1.1 401 ")==0);
    auto response=exchange(wire("POST","/api/v1/login","Origin: https://gaggia.local\r\nContent-Type: application/octet-stream\r\nContent-Length: "+std::to_string(password.size())+"\r\n",password));assert(response.find("HTTP/1.1 201 ")==0);const auto body=response.substr(response.find("\r\n\r\n")+4);assert(body.size()==152);std::string token=body.substr(12,64),csrf=body.substr(86,64);assert(body=="{\"session\":\""+token+"\",\"csrf\":\""+csrf+"\"}");
    auto catalog=exchange(wire("GET","/api/v1/catalog","Authorization: Bearer "+token+"\r\n"));assert(catalog.find("HTTP/1.1 200 ")==0&&catalog.find("{\"generation\":0}")!=std::string::npos);
    std::array<char,16384> encoded{};NativeRecipe recipe{};assert(recipe.name.assign("TLS Double",10));recipe.program.count=1;recipe.program.phases[0].end=2;recipe.program.phases[0].stop.timeMs=30000;size_t length=0;assert(NativeProfileJson::encode(recipe,limits,encoded.data(),encoded.size(),length)==NativeJsonResult::Ok);
    auto created=exchange(wire("POST","/api/v1/profiles/0","Origin: https://gaggia.local\r\nAuthorization: Bearer "+token+"\r\nX-CSRF-Token: "+csrf+"\r\nContent-Type: application/json\r\nContent-Length: "+std::to_string(length)+"\r\n",{encoded.data(),length}));assert(created.find("HTTP/1.1 201 ")==0&&bank.count()==1);
    auto live=exchange(wire("GET","/api/v1/telemetry","Authorization: Bearer "+token+"\r\n"));assert(live.find("HTTP/1.1 200 ")==0&&live.find("\"pressure_bar\":9.000")!=std::string::npos);
    auto summary=exchange(wire("GET","/api/v1/shot","Authorization: Bearer "+token+"\r\n"));assert(summary.find("HTTP/1.1 200 ")==0&&summary.find("\"count\":1")!=std::string::npos);
    auto page=exchange(wire("GET","/api/v1/shot/1/0","Authorization: Bearer "+token+"\r\n"));assert(page.find("HTTP/1.1 200 ")==0&&page.find("\"next_ordinal\":\"1\"")!=std::string::npos&&page.find("\"pressure_bar\":9.000")!=std::string::npos);
    auto logout=exchange(wire("POST","/api/v1/logout","Authorization: Bearer "+token+"\r\nOrigin: https://gaggia.local\r\nX-CSRF-Token: "+csrf+"\r\n"));assert(logout.find("HTTP/1.1 204 ")==0);assert(service.stats().completed==9);
    now+=20;endpoint.prepare(false);assert(service.step(now,true));bool rejected=false;for(unsigned i=0;i<1000;++i){ERR_clear_error();int r=SSL_do_handshake(endpoint.client);if(r!=1&&!SslEndpoint::wait(endpoint.client,r)){assert(SSL_get_verify_result(endpoint.client)==X509_V_ERR_HOSTNAME_MISMATCH);rejected=true;break;}assert(r!=1);assert(service.step(++now,true));}assert(rejected);service.stop();assert(!endpoint.server);
    std::cout<<"9 real OpenSSL TLS 1.2 exchanges over bounded memory BIOs (unauthorized catalog and telemetry, login, authenticated catalog, profile creation, live telemetry, shot summary, trace page, logout), close_notify and wrong hostname rejection passed.\n";
}
int main(int argc,char** argv){assert(argc==3);lifecycleTests();realTls(argv[1],argv[2]);}
