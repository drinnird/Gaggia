#include "LocalEnrollment.h"
#include "StoredEnrollment.h"
#include "WebTestFixtures.h"
#include <cassert>
#include <string>
using namespace gaggia::target;
namespace {
struct Radio {
    bool enabled=false;StationLink current{};unsigned attempts=0,stops=0;
    bool prepared()const{return enabled;}
    bool beginAttempt(){++attempts;current={0,current.epoch+1};return true;}
    void cancelAttempt(){current={0,current.epoch+1};}
    StationLink link()const{return current;}
    void shutdown(){++stops;enabled=false;current={0,current.epoch+1};}
};
struct Service {
    OwnerLogin<HostHmac>& login;WebSessions& sessions;bool active=false;unsigned starts=0,steps=0,stops=0;bool http=false;
    bool start(uint64_t){assert(!active&&(login.ready()||http));active=true;++starts;return true;}
    bool step(uint64_t){assert(active&&(login.ready()||http));++steps;return true;}
    void stop(){active=false;++stops;sessions.revokeAll();}
};
struct Backend {
    WebSessions sessions{sessionPolicy};OwnerLogin<HostHmac> login{sessions,loginPolicy};LocalPasswordProvision<HostHmac> provision;Entropy entropy;
    Radio radio;Service service{login,sessions};StationOwner<Radio,Service> network{radio,service,{100,10,40,25}};
    bool discovery=false,recover=false;
    bool unavailable=false,certFail=false,radioFail=false,installFail=false,changeDuringSlice=false,changeDuringInstall=false,changeDuringBegin=false;
    bool acquired=false,configured=false,started=false;unsigned acquires=0,releases=0,slices=0;PasswordBytes salt{},digest{};
    bool acquire(){if(unavailable||acquired)return false;acquired=true;++acquires;login.clear();return true;}
    bool configureTls(const uint8_t* cert,size_t,const uint8_t*,size_t){assert(acquired&&!started);service.http=!cert;configured=!certFail;return configured;}
    bool startRadio(uint64_t now,std::string_view,std::string_view){assert(configured);if(radioFail)return false;radio.enabled=true;started=true;return network.start(now);}
    bool startDiscovery(){if(radioFail)return false;radio.enabled=discovery=started=true;return true;}
    bool recoverDiscovery(){if(!recover)return false;network.stop();return startDiscovery();}
    bool networkStep(uint64_t now,bool permit){return discovery?true:network.step(now,true,permit);}
    StationLink link()const{return network.state()==StationState::Online?radio.link():StationLink{};}
    bool beginKdf(std::string_view pw){assert(!service.active&&pw==password);const bool ok=provision.begin(pw,rounds,Entropy::read,&entropy);if(changeDuringBegin)++radio.current.epoch;return ok;}
    PasswordWork stepKdf(){assert(!service.active);const auto before=HostHmac::calls;auto r=provision.step(PasswordJob<HostHmac>::MaxSlice);assert(HostHmac::calls-before<=128);++slices;if(changeDuringSlice)++radio.current.epoch;return r;}
    bool installKdf(){assert(!service.active);if(installFail)return false;PasswordRecord r{};if(!provision.take(r))return false;salt=r.salt;digest=r.digest;const bool ok=login.installLocal(r);wipePasswordBytes(r.digest);if(changeDuringInstall)++radio.current.epoch;return ok;}
    bool installStoredVerifier(const PasswordRecord& r){assert(!service.active);return !installFail&&login.installLocal(r)&&login.ready();}
    void release(){assert(acquired);if(started)network.stop();provision.cancel();login.clear();discovery=configured=acquired=started=false;++releases;}
};
constexpr uint8_t der[]={0x30,1,0};
const EnrollmentInput input{"test-network","test-passphrase",password,der,sizeof der,der,sizeof der};
constexpr EnrollmentPolicy policy{500,10000};
using Enrollment=LocalEnrollment<Backend>;
void off(const Backend& b){assert(!b.acquired&&!b.configured&&!b.started&&!b.radio.enabled&&!b.service.active&&!b.login.ready());}
void link(Backend& b){b.radio.current.ipv4=42;}
void waitForDerivation(Enrollment& e,Backend& b,uint64_t now=1){link(b);assert(e.step(now,true,true,true)&&e.state()==EnrollmentState::Deriving);assert(!b.service.active);}
uint64_t complete(Enrollment& e,Backend& b,uint64_t now){while(e.state()==EnrollmentState::Deriving){assert(e.step(++now,true,true,true));assert(!b.service.active);}assert(e.state()==EnrollmentState::Configured&&b.login.ready());return now;}
void success(){
    Backend b;Enrollment e(b,policy);std::string original(password);auto in=input;in.ownerPassword=original;
    assert(e.start(0,true,true,in));assert(e.state()==EnrollmentState::WaitingForLink&&!b.login.ready());
    std::fill(original.begin(),original.end(),'x'); // caller buffers no longer needed
    assert(!e.start(0,true,true,input));assert(e.step(1,true,true,true)&&!b.service.active);
    waitForDerivation(e,b,2);auto now=complete(e,b,2);
    assert(b.slices==(rounds+127)/128&&b.digest==reference(password,b.salt,rounds));
    assert(e.step(++now,false,true,false)&&!b.service.active);
    assert(e.step(++now,false,true,true)&&b.service.active&&b.service.starts==1);
    // The actual owner-login object must authenticate the derived password.
    auto login=b.login.start(true,loginPolicy.authority,loginPolicy.origin,password,now);assert(login.status==202);
    WebCredentials creds{};unsigned status=202;while(status==202)status=b.login.poll(login.ticket,++now,128,Entropy::read,&b.entropy,creds);
    assert(status==201);VerifiedAccess access{};assert(b.sessions.authorize({true,"gaggia.local","https://gaggia.local",creds.session.view(),{}},ApiMethod::Get,now,access)==0);
    ++b.radio.current.epoch;assert(e.step(++now,false,true,true)&&!b.service.active);assert(b.sessions.authorize({true,"gaggia.local","https://gaggia.local",creds.session.view(),{}},ApiMethod::Get,now,access)==401);
    assert(e.step(++now,false,true,true)&&b.service.active&&b.service.starts==2);
    assert(e.step(++now,false,true,false)&&!b.service.active&&b.login.ready());
    assert(e.step(++now,false,true,true)&&b.service.active&&b.service.starts==3);
    assert(!e.step(++now,false,false,true)&&e.failure()==EnrollmentFailure::Permission);off(b);
    e.stop();assert(b.releases==1);e.stop();assert(b.releases==1);
    assert(!e.start(now-1,true,true,input)&&e.failure()==EnrollmentFailure::Clock);
    std::cout<<"Real PBKDF2 verifier, independent OpenSSL reference, "<<b.slices<<" bounded derivation slices, real owner login, same-address reconnection revocation and explicit teardown passed.\n";
}
void failures(){
    {Backend b;Enrollment e(b,policy);assert(!e.start(0,false,true,input));assert(!e.start(0,true,false,input));assert(!b.acquires);auto bad=input;
     for(unsigned i=0;i<8;++i){bad=input;switch(i){case 0:bad.ssid={};break;case 1:bad.wifiPassword="short";break;case 2:bad.ownerPassword="short";break;case 3:bad.cert=nullptr;break;case 4:bad.certLen=4097;break;case 5:bad.keyLen=1025;break;case 6:bad.ssid=std::string_view("x\0y",3);break;case 7:bad.ownerPassword=std::string_view("long-enough\0secret",18);break;}assert(!e.start(0,true,true,bad)&&e.failure()==EnrollmentFailure::InvalidInput);}
     b.unavailable=true;assert(!e.start(0,true,true,input)&&e.failure()==EnrollmentFailure::Unavailable&&!b.releases);off(b);}
    for(unsigned i=0;i<12;++i){Backend b;Enrollment e(b,policy);EnrollmentFailure expected=EnrollmentFailure::None;
        if(i==0)b.certFail=true;
        if(i==1)b.radioFail=true;
        if(i==2)b.entropy.fail=true;
        if(i==3)b.changeDuringBegin=true;
        if(i==0||i==1){expected=i==0?EnrollmentFailure::Certificate:EnrollmentFailure::Radio;assert(!e.start(0,true,true,input));}
        else{assert(e.start(0,true,true,input));switch(i){
            case 2:case 3:link(b);assert(!e.step(1,true,true,true));expected=i==2?EnrollmentFailure::EntropyOrKdf:EnrollmentFailure::LinkChanged;break;
            case 4:assert(!e.step(500,true,true,true));expected=EnrollmentFailure::LinkTimeout;break;
            case 5:waitForDerivation(e,b);assert(!e.step(10001,true,true,true));expected=EnrollmentFailure::KdfTimeout;break;
            case 6:waitForDerivation(e,b);++b.radio.current.epoch;assert(!e.step(2,true,true,true));expected=EnrollmentFailure::LinkChanged;break;
            case 7:waitForDerivation(e,b);b.changeDuringSlice=true;assert(!e.step(2,true,true,true));expected=EnrollmentFailure::LinkChanged;break;
            case 8:waitForDerivation(e,b);HostHmac::failAt=HostHmac::calls+1;assert(!e.step(2,true,true,true));HostHmac::failAt=0;expected=EnrollmentFailure::EntropyOrKdf;break;
            case 9:waitForDerivation(e,b);assert(!e.step(2,false,true,true));expected=EnrollmentFailure::Permission;break;
            case 10:waitForDerivation(e,b);assert(!e.step(0,true,true,true));expected=EnrollmentFailure::Clock;break;
            case 11:waitForDerivation(e,b);assert(!e.step(2,true,false,true));expected=EnrollmentFailure::Permission;break;
        }}
        assert(e.state()==EnrollmentState::Failed&&e.failure()==expected&&b.releases==1&&b.service.starts==0);off(b);
        assert(!e.step(50000,true,true,true));assert(!e.start(50000,true,true,input));e.stop();assert(b.releases==1);
    }
    // Installation error and a link-identity race during installation after a
    // genuine completed KDF. Neither can admit a listener.
    for(bool race:{false,true}){Backend b;Enrollment e(b,policy);b.installFail=!race;b.changeDuringInstall=race;assert(e.start(0,true,true,input));waitForDerivation(e,b);uint64_t now=1;while(e.state()==EnrollmentState::Deriving)e.step(++now,true,true,true);assert(e.state()==EnrollmentState::Failed&&e.failure()==(race?EnrollmentFailure::LinkChanged:EnrollmentFailure::Install)&&!b.service.starts);off(b);}
    // Repeated early cancel and late callbacks never auto-restart enrollment.
    Backend b;Enrollment e(b,policy);for(uint64_t i=0;i<1000;++i){assert(e.start(i*4,true,true,input));waitForDerivation(e,b,i*4+1);assert(e.step(i*4+2,true,true,true));e.stop();off(b);link(b);assert(!e.step(i*4+3,true,true,true));}assert(b.releases==1000&&!b.service.starts);
    std::cout<<"Permission and input bounds, unavailable owner, certificate/radio/entropy/KDF/install failure, link changes, deadline and clock regression, 1000 partial enrollment cancellations and no premature service admission passed.\n";
}
}
static void staging(){
    PendingEnrollment stage;assert(!stage.ready()&&!validEnrollmentInput(stage.input()));
    auto bad=input;bad.keyLen=1025;assert(!stage.stage(bad)&&!stage.ready());
    std::string ssid(32,'s'),wifi(63,'w'),owner(128,'o');std::array<uint8_t,4096> cert{};std::array<uint8_t,1024> key{};cert.fill(0xa5);key.fill(0x5a);
    EnrollmentInput maximum{ssid,wifi,owner,cert.data(),cert.size(),key.data(),key.size()};assert(stage.stage(maximum)&&stage.ready());assert(!stage.stage(input));auto view=stage.input();
    ssid.assign(32,'x');wifi.assign(63,'x');owner.assign(128,'x');cert.fill(0);key.fill(0);
    assert(view.ssid==std::string(32,'s')&&view.wifiPassword==std::string(63,'w')&&view.ownerPassword==std::string(128,'o')&&view.cert[4095]==0xa5&&view.key[1023]==0x5a);
    stage.wipe();assert(!stage.ready()&&!validEnrollmentInput(stage.input()));
    // Inspect previously obtained views while the owner object is still alive.
    for(auto v:{view.ssid,view.wifiPassword,view.ownerPassword})for(char c:v)assert(c==0);
    for(size_t i=0;i<view.certLen;++i)assert(view.cert[i]==0);
    for(size_t i=0;i<view.keyLen;++i)assert(view.key[i]==0);
    assert(stage.stage(input));Backend b;Enrollment e(b,policy);assert(e.start(0,true,true,stage.input()));stage.wipe();waitForDerivation(e,b);complete(e,b,1);e.stop();off(b);
    std::cout<<"Maximum-bound credential handoff, duplicate rejection, caller-buffer independence, explicit wipe and enrollment after handoff passed.\n";
}
static void storedRestore(){
    PasswordRecord verifier{PasswordRecord::Version,rounds,{},{}};verifier.salt.fill(0x42);verifier.digest=reference(password,verifier.salt,rounds);
    StoredEnrollmentInput saved{input.ssid,input.wifiPassword,input.cert,input.certLen,input.key,input.keyLen,verifier};
    StoredEnrollmentPayload encoded,decoded;StoredEnrollmentInput view{};
    {std::string ssid(32,'s'),wifi(63,'w');std::array<uint8_t,4096> cert{};std::array<uint8_t,1024> key{};cert.fill(0xa5);key.fill(0x5a);
     StoredEnrollmentInput max{ssid,wifi,cert.data(),cert.size(),key.data(),key.size(),verifier};assert(encoded.encode(max));assert(decoded.decodeAuthenticated(encoded.data(),encoded.Size,true,view));
     assert(view.ssid==ssid&&view.wifiPassword==wifi&&view.certLen==cert.size()&&view.keyLen==key.size()&&view.cert[4095]==0xa5&&view.key[1023]==0x5a);
     max.wifiPassword="short";assert(!encoded.encode(max));for(size_t j=0;j<encoded.Size;++j)assert(encoded.data()[j]==0);}
    assert(encoded.encode(saved));assert(!decoded.decodeAuthenticated(encoded.data(),encoded.Size,false,view));
    assert(!decoded.decodeAuthenticated(encoded.data(),encoded.Size-1,true,view));
    assert(decoded.decodeAuthenticated(encoded.data(),encoded.Size,true,view));
    assert(view.ssid==saved.ssid&&view.wifiPassword==saved.wifiPassword&&view.verifier.digest==verifier.digest&&view.certLen==saved.certLen&&view.keyLen==saved.keyLen);
    std::array<uint8_t,StoredEnrollmentPayload::Size> changed{};
    for(size_t i:{0u,3u,4u,5u,7u,9u,10u,43u,106u,4202u,5226u,5227u}){
        std::copy_n(encoded.data(),changed.size(),changed.begin());changed[i]=0xff;
        assert(!decoded.decodeAuthenticated(changed.data(),changed.size(),true,view));assert(!view.verifier.valid()&&view.ssid.empty());
        for(size_t j=0;j<decoded.Size;++j)assert(decoded.data()[j]==0);
    }
    assert(decoded.decodeAuthenticated(encoded.data(),encoded.Size,true,view));
    auto restore=[&](Enrollment& e,bool local,bool net,bool auth){return e.restore(0,local,net,auth,view.ssid,view.wifiPassword,view.cert,view.certLen,view.key,view.keyLen,view.verifier);};
    for(unsigned i=0;i<7;++i){Backend b;Enrollment e(b,policy);b.certFail=i==3;b.installFail=i==4;b.radioFail=i==5;b.unavailable=i==6;
        assert(!restore(e,i!=0,i!=1,i!=2));off(b);assert(!b.service.starts);assert(b.acquires==(i>=3&&i<=5?1u:0u));}
    {Backend b;Enrollment e(b,policy);assert(restore(e,true,true,true));assert(!e.step(500,true,true,true));off(b);assert(e.failure()==EnrollmentFailure::LinkTimeout);}
    {Backend b;b.recover=true;Enrollment e(b,policy);assert(restore(e,true,true,true));assert(e.step(500,true,true,true)&&b.discovery&&e.state()==EnrollmentState::Configured&&!b.service.active);e.stop();off(b);}
    {Backend b;Enrollment e(b,policy);assert(e.restoreOffline(0,true,true,true,view.cert,view.certLen,view.key,view.keyLen,view.verifier));assert(e.step(1,true,true,true)&&b.discovery&&b.login.ready()&&!b.service.active);e.stop();off(b);}
    {Backend b;Enrollment e(b,policy);assert(restore(e,true,true,true));assert(!e.step(1,false,true,true));off(b);}
    Backend b;Enrollment e(b,policy);assert(restore(e,true,true,true));decoded.wipe();assert(e.state()==EnrollmentState::WaitingForLink&&!b.service.active);
    assert(e.step(1,true,true,true)&&!b.service.active);link(b);assert(e.step(2,true,true,true)&&e.state()==EnrollmentState::Configured&&!b.service.active);
    assert(e.step(3,false,true,true)&&b.service.active&&b.slices==0);
    uint64_t now=3;auto login=b.login.start(true,loginPolicy.authority,loginPolicy.origin,password,now);assert(login.status==202);
    WebCredentials creds{};unsigned status=202;while(status==202)status=b.login.poll(login.ticket,++now,128,Entropy::read,&b.entropy,creds);assert(status==201);
    e.stop();off(b);wipePasswordBytes(view.verifier.digest);wipePasswordBytes(view.verifier.salt);wipePasswordBytes(verifier.digest);wipePasswordBytes(verifier.salt);encoded.wipe();for(size_t i=0;i<encoded.Size;++i)assert(encoded.data()[i]==0);
    std::cout<<"Stored credential payload canonical validation, authenticated admission, failure cleanup, link-gated restore and real owner login passed. No protected store or target boot path exercised.\n";
}
void nativeHttpRestore(){
    {Backend b;Enrollment e(b,policy);assert(!e.restoreHttp(0,false,true,true));assert(!e.restoreHttp(0,true,false,true));assert(!e.restoreHttp(0,true,true,true,"unexpected","test-passphrase"));assert(!b.acquires);}
    {Backend b;Enrollment e(b,policy);assert(e.restoreHttp(0,true,true,true));assert(e.step(1,true,true,true)&&b.discovery&&!b.login.ready()&&!b.service.active&&b.slices==0);e.stop();off(b);}
    {Backend b;Enrollment e(b,policy);assert(e.restoreHttp(0,true,true,false,"test-network","test-passphrase"));assert(e.step(1,true,true,true)&&!b.service.active);link(b);assert(e.step(2,true,true,true)&&e.state()==EnrollmentState::Configured&&!b.service.active);assert(e.step(3,false,true,true)&&b.service.active&&!b.login.ready()&&!b.slices);e.stop();off(b);}
    {Backend b;Enrollment e(b,policy);b.certFail=true;assert(!e.restoreHttp(0,true,true,true));off(b);}
    {Backend b;Enrollment e(b,policy);b.recover=true;assert(e.restoreHttp(0,true,true,false,"test-network","test-passphrase"));assert(e.step(500,true,true,true)&&b.discovery&&!b.service.active);e.stop();off(b);}
    std::cout<<"Native HTTP offline discovery, saved network restore, link timeout recovery and no password derivation passed.\n";
}
int main(){nativeHttpRestore();storedRestore();staging();success();failures();assert(validEnrollmentInput(input));auto bad=input;bad.wifiPassword=std::string_view("password\0more",13);assert(!validEnrollmentInput(bad));EnrollmentPublication pub;for(unsigned i=0;i<5;++i)for(unsigned j=0;j<=unsigned(EnrollmentFailure::Install);++j)for(bool allowed:{false,true})for(bool serving:{false,true}){EnrollmentStatus s{EnrollmentState(i),EnrollmentFailure(j),allowed,serving};pub.publish(s);const auto got=pub.snapshot();assert(got.state==s.state&&got.failure==s.failure&&got.allowed==allowed&&got.serving==serving);}std::cout<<"Strict credential staging and 240 coherent secret-free enrollment status combinations passed.\n";}
