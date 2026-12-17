#include "HttpRequestFrame.h"
#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <openssl/crypto.h>
#include <cassert>
#include <iostream>
#include <random>
#include <string>
using namespace gaggia::target;
struct HostHmac {
    std::array<uint8_t,128> key{};size_t length=0;
    static inline uint64_t calls=0,failAt=0;static inline bool failBegin=false;
    bool begin(const uint8_t* data,size_t n){end();if(failBegin||n>key.size())return false;std::copy_n(data,n,key.begin());length=n;return n!=0;}
    bool sign(const uint8_t* data,size_t n,uint8_t* out){++calls;if(calls==failAt)return false;unsigned count=0;return length&&HMAC(EVP_sha256(),key.data(),int(length),data,n,out,&count)&&count==32;}
    void end(){OPENSSL_cleanse(key.data(),key.size());length=0;}
};
struct Entropy {std::mt19937 rng{981};bool fail=false,zero=false;static bool read(void* c,uint8_t* out,size_t n){auto& e=*static_cast<Entropy*>(c);if(e.fail)return false;for(size_t i=0;i<n;++i)out[i]=e.zero?0:uint8_t(e.rng());return true;}};
constexpr std::string_view password="My espresso passphrase 2026!"; // Test fixture only; not a device default.
constexpr uint32_t rounds=PasswordRecord::MinRounds;
constexpr WebSessionPolicy sessionPolicy{"gaggia.local","https://gaggia.local",1000000000,2000000000,1000000,20};
constexpr OwnerLoginPolicy loginPolicy{"gaggia.local","https://gaggia.local",60000000,30000000,5};
static PasswordBytes reference(std::string_view pw,const PasswordBytes& salt,uint32_t count){PasswordBytes out{};assert(PKCS5_PBKDF2_HMAC(pw.data(),int(pw.size()),salt.data(),int(salt.size()),int(count),EVP_sha256(),int(out.size()),out.data())==1);return out;}
static PasswordRecord provision(Entropy& e){
    LocalPasswordProvision<HostHmac> p;PasswordRecord record{};
    assert(!p.begin("short",rounds,Entropy::read,&e));assert(!p.begin(password,rounds-1,Entropy::read,&e));assert(!p.begin(password,PasswordRecord::MaxRounds+1,Entropy::read,&e));
    e.fail=true;assert(!p.begin(password,rounds,Entropy::read,&e));e.fail=false;e.zero=true;assert(!p.begin(password,rounds,Entropy::read,&e));e.zero=false;
    assert(p.begin(password,rounds,Entropy::read,&e));assert(!p.begin(password,rounds,Entropy::read,&e));assert(!p.take(record));
    auto prev=HostHmac::calls;assert(p.step(0)==PasswordWork::Pending&&HostHmac::calls==prev);
    std::mt19937 rng(88);PasswordWork result=PasswordWork::Pending;unsigned slices=0;while(result==PasswordWork::Pending){const unsigned budget=1+rng()%256;const auto before=HostHmac::calls;result=p.step(budget);assert(HostHmac::calls-before<=std::min(budget,128u));++slices;}
    assert(result==PasswordWork::Done&&HostHmac::calls-prev==rounds);assert(p.take(record)&&record.valid());assert(record.digest==reference(password,record.salt,record.rounds));PasswordRecord other{};assert(!p.take(other));
    std::cout<<"PBKDF2-HMAC-SHA256 600000-round provision matches OpenSSL reference; "<<slices<<" bounded slices.\n";
    return record;
}
static void encoding(const PasswordRecord& record){PasswordImage img{};assert(encodePasswordRecord(record,img));PasswordRecord r{};assert(decodePasswordRecord(img.data(),img.size(),r)&&r.salt==record.salt&&r.digest==record.digest&&r.rounds==record.rounds);
    for(size_t n=0;n<img.size();++n)assert(!decodePasswordRecord(img.data(),n,r)&&!r.valid());
    auto copy=img;copy[0]=2;assert(!decodePasswordRecord(copy.data(),copy.size(),r));copy=img;std::fill_n(copy.begin()+4,4,0);assert(!decodePasswordRecord(copy.data(),copy.size(),r));copy=img;std::fill_n(copy.begin()+8,32,0);assert(!decodePasswordRecord(copy.data(),copy.size(),r));copy=img;std::fill_n(copy.begin()+40,32,0);assert(!decodePasswordRecord(copy.data(),copy.size(),r));
    assert(!encodePasswordRecord(r,copy));assert(std::all_of(copy.begin(),copy.end(),[](auto b){return b==0;}));
    std::cout<<"72 truncated credential images and malformed version, work factor, salt and digest rejected.\n";
}
static void jobFaults(const PasswordRecord& r){PasswordJob<HostHmac> j;HostHmac::failBegin=true;assert(!j.begin(password,r.salt,{rounds}));HostHmac::failBegin=false;assert(j.begin(password,r.salt,{rounds}));HostHmac::failAt=HostHmac::calls+3;assert(j.step(128)==PasswordWork::Failed);PasswordBytes out{};assert(!j.take(out));j.cancel();HostHmac::failAt=0;assert(j.begin(password,r.salt,{rounds}));assert(j.step(100000)==PasswordWork::Pending&&j.completedRounds()==128);j.cancel();assert(j.completedRounds()==0&&j.step(128)==PasswordWork::Idle);}
static unsigned finish(OwnerLogin<HostHmac>& gate,uint32_t ticket,uint64_t now,Entropy& e,WebCredentials& creds){unsigned status=202;uint32_t polls=0;auto calls=HostHmac::calls;while(status==202){const auto before=HostHmac::calls;status=gate.poll(ticket,now+polls,128,Entropy::read,&e,creds);assert(HostHmac::calls-before<=128);assert(++polls<=rounds/128+2);}assert(HostHmac::calls-calls==rounds);return status;}
static std::string wire(std::string_view method,std::string_view path,std::string_view headers,std::string_view body={}){
    return std::string(method)+" "+std::string(path)+" HTTP/1.1\r\nHost: gaggia.local\r\n"+std::string(headers)+"\r\n"+std::string(body);
}
static FramedRequest completeFrame(const std::string& text){HttpRequestFrame f;assert(f.advance(text.data(),text.size()).state==FrameState::Complete);FramedRequest r{};assert(f.take(r));assert(!f.take(r)); // take resets output even on duplicate
    HttpRequestFrame second;assert(second.advance(text.data(),text.size()).state==FrameState::Complete&&second.take(r));return r;}
static void framing(){
    auto sample=wire("POST","/api/v1/login","Origin: https://gaggia.local\r\nContent-Type: application/octet-stream\r\nContent-Length: "+std::to_string(password.size())+"\r\n",password);
    for(size_t split=0;split<sample.size();++split){HttpRequestFrame f;assert(f.advance(sample.data(),split).state==FrameState::NeedMore);assert(f.advance(sample.data(),sample.size()).state==FrameState::Complete);FramedRequest r{};assert(f.take(r)&&r.body==password&&r.path=="/api/v1/login"&&r.count==4);assert(!f.take(r));}
    HttpRequestFrame bytewise;for(size_t n=0;n<sample.size();++n)assert(bytewise.advance(sample.data(),n).state==FrameState::NeedMore);assert(bytewise.advance(sample.data(),sample.size()).state==FrameState::Complete);
    auto rejected=[](const std::string& request,unsigned status){HttpRequestFrame f;auto r=f.advance(request.data(),request.size());assert(r.state==FrameState::Rejected&&r.status==status);FramedRequest req{};assert(!f.take(req));};
    for(auto extra:{"Host: other.test\r\n","Content-Length: 0\r\nContent-Length: 0\r\n","Content-Length: 0\r\ncontent-length: 1\r\n","Transfer-Encoding: chunked\r\n","Content-Length: 0\r\nTransfer-Encoding: chunked\r\n","Content-Length: 0, 0\r\n","Content-Length: +1\r\n","Content-Length: -1\r\n","Content-Length : 0\r\n"," Origin: https://evil.test\r\n","X-Test: hi\nthere\r\n","Origin: a\r\norigin: b\r\n","Authorization: a\r\nauthorization: b\r\n","X-CSRF-Token: a\r\nx-csrf-token: b\r\n","Content-Type: a\r\ncontent-type: b\r\n","Expect: 100-continue\r\n","Upgrade: websocket\r\n"})rejected(wire("POST","/api/v1/login",extra),400);
    rejected(wire("POST","/api/v1/login","Content-Length: 16385\r\n"),413);
    rejected(wire("POST","/api/v1/login","Content-Length: 999999999999999999999999\r\n"),413);
    rejected(wire("POST","/api/v1/login","Content-Encoding: gzip\r\n"),415);
    rejected(wire("GET","/api/v1/catalog","Content-Length: 1\r\n","x"),400);
    rejected(wire("POST","/api/v1/login","Content-Length: 1\r\n","xx"),400);
    rejected(wire("POST","/api/v1/login","","x"),400);
    rejected(wire("GET","/api/v1/catalog","")+wire("GET","/api/v1/catalog",""),400);
    rejected("GET /api/v1/catalog HTTP/1.1\r\n\r\n",400);
    rejected("GET /api/v1/catalog HTTP/1.0\r\nHost: gaggia.local\r\n\r\n",505);
    rejected(wire("CONNECT","/api/v1/catalog",""),405);
    for(auto path:{"http://gaggia.local/api/v1/catalog","//gaggia.local/api/v1/catalog","/api/v1/%63atalog","/api/v1/catalog?x=1","/api/v1/catalog#x"})rejected(wire("GET",path,""),400);
    rejected(wire("GET",std::string("/")+std::string(129,'x'),""),414);
    rejected(wire("GET","/api/v1/catalog","X-Test: "+std::string(1025,'x')+"\r\n"),431);
    std::string many;for(int i=0;i<33;++i)many+="X-Test: a\r\n";rejected(wire("GET","/api/v1/catalog",many),431);
    rejected(std::string(4096,'x'),431);
    auto body=std::string(16384,'a');auto max=wire("POST","/api/v1/profiles/0","Content-Length: 16384\r\n",body);auto req=completeFrame(max);assert(req.body.size()==body.size());
    std::mt19937 rng(22);for(unsigned i=0;i<10000;++i){std::string bad;const size_t len=1+rng()%256;for(size_t j=0;j<len;++j)bad.push_back(char(rng()%256));bad+="\r\n\r\n";HttpRequestFrame f;auto result=f.advance(bad.data(),bad.size());assert(result.state!=FrameState::Complete);}
    std::cout<<sample.size()<<" request fragmentation splits, bytewise reception, body/header bounds, duplicate length/TE and 10000 malformed wire inputs passed.\n";
}
static void loginTest(const PasswordRecord& r,Entropy& e){
    WebSessions sessions(sessionPolicy);OwnerLogin<HostHmac> gate(sessions,loginPolicy);WebCredentials creds{};const auto host=loginPolicy.authority,origin=loginPolicy.origin;
    assert(gate.start(true,host,origin,password,0).status==503);assert(gate.installLocal(r));
    auto before=HostHmac::calls;
    for(unsigned i=0;i<10000;++i){assert(gate.start(false,host,origin,password,1).status==403);assert(gate.start(true,host,"https://other.test",password,1).status==403);assert(gate.start(true,"evil.test",origin,password,1).status==403);}
    assert(HostHmac::calls==before);
    auto bad=gate.start(true,host,origin,"bad password",2);assert(bad.status==202&&bad.ticket);assert(gate.start(true,host,origin,password,2).status==429);assert(gate.poll(bad.ticket+1,2,128,Entropy::read,&e,creds)==404);assert(finish(gate,bad.ticket,2,e,creds)==401);assert(creds.session.text==WebToken{}.text);
    auto good=gate.start(true,host,origin,password,6000);assert(good.status==202);assert(finish(gate,good.ticket,6000,e,creds)==201);assert(gate.poll(good.ticket,12000,128,Entropy::read,&e,creds)==404);
    auto loginWire=wire("POST","/api/v1/login","Origin: https://gaggia.local\r\nContent-Type: application/octet-stream\r\nContent-Length: "+std::to_string(password.size())+"\r\n",password);auto frame=completeFrame(loginWire);assert(startFramedLogin(gate,false,frame,12001).status==403);good=startFramedLogin(gate,true,frame,12001);assert(good.status==202);assert(finish(gate,good.ticket,12001,e,creds)==201);
    const auto issued=creds;WebRequestSecurity sec{true,host,origin,issued.session.view(),issued.csrf.view()};VerifiedAccess access{};assert(sessions.authorize(sec,ApiMethod::Post,18000,access)==0&&access.write);
    constexpr PhaseLimits limits{12,12,100,200,180000};ProfileLibrary bank(limits);ProfileSelection selection;ProfileApi api(bank,selection,limits,{100,1000000});AuthenticatedProfileApi auth(sessions,api);std::array<char,16384> out{},body{};NativeRecipe recipe{};assert(recipe.name.assign("Double",6));recipe.program.count=1;recipe.program.phases[0].end=2;recipe.program.phases[0].stop.timeMs=30000;size_t n=0;assert(NativeProfileJson::encode(recipe,limits,body.data(),body.size(),n)==NativeJsonResult::Ok);HeaderAuthenticatedProfileApi headers(auth);auto request=wire("POST","/api/v1/profiles/0","Origin: https://gaggia.local\r\nAuthorization: Bearer "+std::string(issued.session.view())+"\r\nX-CSRF-Token: "+std::string(issued.csrf.view())+"\r\nContent-Type: application/json\r\nContent-Length: "+std::to_string(n)+"\r\n",{body.data(),n});auto profileFrame=completeFrame(request);assert(handleFramedProfile(headers,true,profileFrame,18001,out.data(),out.size()).status==201&&bank.count()==1);
    assert(!gate.installLocal(PasswordRecord{}));assert(sessions.authorize(sec,ApiMethod::Get,18002,access)==0);
    auto job=gate.start(true,host,origin,password,18003);assert(job.status==202);assert(gate.cancel(job.ticket));assert(gate.poll(job.ticket,18003,128,Entropy::read,&e,creds)==404);
    job=gate.start(true,host,origin,password,18004);assert(job.status==202);assert(gate.poll(job.ticket,18004+loginPolicy.jobLifetimeUs,128,Entropy::read,&e,creds)==404);assert(gate.start(true,host,origin,password,18005+loginPolicy.jobLifetimeUs).status==429);
    job=gate.start(true,host,origin,password,60000001);assert(job.status==202);e.fail=true;assert(finish(gate,job.ticket,60000001,e,creds)==503);e.fail=false;assert(creds.session.text==WebToken{}.text);
    assert(gate.start(true,host,origin,password,60000000).status==503);assert(gate.start(true,host,origin,password,90000000).status==503);assert(sessions.authorize(sec,ApiMethod::Get,90000000,access)==401&&!access.authenticated);
    std::cout<<"30000 origin/TLS/host rejections without KDF; wrong password, correct login, one-use ticket, rate limiting, cancellation, timeout, entropy failure and clock regression verified. Authenticated profile creation passed.\n";
}
int main(){Entropy e;auto record=provision(e);encoding(record);jobFaults(record);framing();loginTest(record,e);std::cout<<"Credential candidate tests passed; no real password, device key or session token logged.\n";}
