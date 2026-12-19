#include "LocalEnrollment.h"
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
    OwnerLogin<HostHmac>& login;WebSessions& sessions;bool active=false;unsigned starts=0,steps=0,stops=0;
    bool start(uint64_t){assert(!active&&login.ready());active=true;++starts;return true;}
    bool step(uint64_t){assert(active&&login.ready());++steps;return true;}
    void stop(){active=false;++stops;sessions.revokeAll();}
};
struct Backend {
    WebSessions sessions{sessionPolicy};OwnerLogin<HostHmac> login{sessions,loginPolicy};LocalPasswordProvision<HostHmac> provision;Entropy entropy;
    Radio radio;Service service{login,sessions};StationOwner<Radio,Service> network{radio,service,{100,10,40,25}};
    bool unavailable=false,certFail=false,radioFail=false,installFail=false,changeDuringSlice=false,changeDuringInstall=false,changeDuringBegin=false;
    bool acquired=false,configured=false,started=false;unsigned acquires=0,releases=0,slices=0;PasswordBytes salt{},digest{};
    bool acquire(){if(unavailable||acquired)return false;acquired=true;++acquires;login.clear();return true;}
    bool configureTls(const uint8_t*,size_t,const uint8_t*,size_t){assert(acquired&&!started);configured=!certFail;return configured;}
    bool startRadio(uint64_t now,std::string_view,std::string_view){assert(configured);if(radioFail)return false;radio.enabled=true;started=true;return network.start(now);}
    bool networkStep(uint64_t now,bool permit){return network.step(now,true,permit);}
    StationLink link()const{return network.state()==StationState::Online?radio.link():StationLink{};}
    bool beginKdf(std::string_view pw){assert(!service.active&&pw==password);const bool ok=provision.begin(pw,rounds,Entropy::read,&entropy);if(changeDuringBegin)++radio.current.epoch;return ok;}
    PasswordWork stepKdf(){assert(!service.active);const auto before=HostHmac::calls;auto r=provision.step(PasswordJob<HostHmac>::MaxSlice);assert(HostHmac::calls-before<=128);++slices;if(changeDuringSlice)++radio.current.epoch;return r;}
    bool installKdf(){assert(!service.active);if(installFail)return false;PasswordRecord r{};if(!provision.take(r))return false;salt=r.salt;digest=r.digest;const bool ok=login.installLocal(r);wipePasswordBytes(r.digest);if(changeDuringInstall)++radio.current.epoch;return ok;}
    void release(){assert(acquired);if(started)network.stop();provision.cancel();login.clear();configured=acquired=started=false;++releases;}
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
int main(){success();failures();assert(validEnrollmentInput(input));auto bad=input;bad.wifiPassword=std::string_view("password\0more",13);assert(!validEnrollmentInput(bad));EnrollmentPublication pub;for(unsigned i=0;i<5;++i)for(unsigned j=0;j<=unsigned(EnrollmentFailure::Install);++j)for(bool allowed:{false,true})for(bool serving:{false,true}){EnrollmentStatus s{EnrollmentState(i),EnrollmentFailure(j),allowed,serving};pub.publish(s);const auto got=pub.snapshot();assert(got.state==s.state&&got.failure==s.failure&&got.allowed==allowed&&got.serving==serving);}std::cout<<"Strict credential staging and 240 coherent secret-free enrollment status combinations passed.\n";}
