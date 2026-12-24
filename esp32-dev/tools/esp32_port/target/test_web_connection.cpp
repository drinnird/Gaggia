#include "WebTestFixtures.h"
#include "WebTransportPump.h"
using Conn=WebConnection<HostHmac>;
static std::string drain(Conn& c,uint64_t now,size_t max=1024){std::string out;while(c.state()==ConnectionState::Sending){auto s=c.outgoing(now);assert(!s.empty());assert(c.outgoing(now)==s);auto n=std::min(max,s.size());out.append(s.data(),n);assert(c.acknowledge(0,now));assert(c.acknowledge(n,now));}assert(c.state()==ConnectionState::Closed);return out;}
static std::string_view body(const std::string& response,unsigned status){if(response.find("HTTP/1.1 "+std::to_string(status)+" ")!=0)std::cerr<<"Expected "<<status<<", got "<<response.substr(0,response.find("\r\n"))<<"\n";assert(response.find("HTTP/1.1 "+std::to_string(status)+" ")==0);auto sep=response.find("\r\n\r\n");assert(sep!=std::string::npos);auto p=response.find("Content-Length: ");if(status==204){assert(p==std::string::npos&&response.size()==sep+4);}else{assert(p!=std::string::npos);assert(std::stoul(response.substr(p+16))==response.size()-sep-4);}assert(response.find("Cache-Control: no-store\r\n")!=std::string::npos);assert(response.find("Connection: close\r\n")!=std::string::npos);return std::string_view(response).substr(sep+4);}
struct FakeIo {
    std::string input,output;size_t at=0,calls=0;bool waitRead=false,waitWrite=false,fail=false;const char* previous=nullptr;size_t previousSize=0;
    TransportIo read(char* p,size_t n){++calls;if(fail)return {TransportIoState::Error,0};if(waitRead){waitRead=false;return {TransportIoState::Wait,0};}if(at==input.size())return {TransportIoState::End,0};auto count=std::min({n,input.size()-at,size_t(7)});std::copy_n(input.data()+at,count,p);at+=count;waitRead=true;return {TransportIoState::Progress,count};}
    TransportIo write(const char* p,size_t n){++calls;if(fail)return {TransportIoState::Error,0};if(waitWrite){assert(p==previous&&n==previousSize);waitWrite=false;auto count=std::min(n,size_t(11));output.append(p,count);return {TransportIoState::Progress,count};}previous=p;previousSize=n;waitWrite=true;return {TransportIoState::Wait,0};}
};
static void transportTest(Conn& c,uint64_t now,const std::string& request){
    FakeIo io;io.input=request;WebTransportPump<Conn,FakeIo> pump(c,io);assert(pump.begin(true,now));unsigned steps=0;bool running=true;while(running){const auto calls=io.calls;running=pump.step(++now);assert(io.calls-calls<=1);assert(++steps<500);}assert(body(io.output,401).empty());assert(c.state()==ConnectionState::Closed);
    io={};io.waitRead=true;assert(pump.begin(true,++now));assert(pump.step(now));assert(!pump.step(now+1000000));assert(io.output.empty());
    now+=1000001;io={};io.fail=true;assert(pump.begin(true,now));assert(!pump.step(now));assert(c.state()==ConnectionState::Closed);
    std::cout<<steps<<" transport ticks with fragmented reads and write retries; one I/O per tick, identical retry buffer, read timeout and disconnect tested.\n";
}
#if defined(GAGGIA_OPERATIONAL_HTTP)
static ProfileApiReply interfaceScanFixture(const ProfileApiRequest& req,const VerifiedAccess& a,uint64_t,char*,size_t){
    if(req.path!="/api/v1/wifi/scan")return {404,0};
    return {req.method==ApiMethod::Post&&a.authenticated&&a.read&&a.write&&a.sameOrigin&&a.csrf?202u:403u,0};
}
static void operationalHttpTest(){
    Entropy e;PasswordRecord record{PasswordRecord::Version,rounds,{},{}};assert(Entropy::read(&e,record.salt.data(),record.salt.size()));record.digest=reference(password,record.salt,rounds);
    WebSessions sessions(sessionPolicy);OwnerLogin<HostHmac> login(sessions,loginPolicy);assert(login.installLocal(record));
    const PhaseLimits limits{12,12,100,200,180000,85,98};ProfileLibrary bank(limits);ProfileSelection sel;ProfileApi api(bank,sel,limits,{100,1000000});CommunityPreviewApi community({80000,100000,12000,8000,180000,200000,100000,30000,5000});AuthenticatedProfileApi auth(sessions,api,nullptr,&community,nullptr,nullptr,nullptr,interfaceScanFixture);HeaderAuthenticatedProfileApi headers(auth);Conn c(login,sessions,headers,{1000000,30000000,1000000},Entropy::read,&e);
    assert(!c.begin(false,0));sessions.setLocalHttpAddress("192.168.1.174");c.setInterfaceOnly(true);uint64_t now=1;
    auto request=[&](const std::string& wire){assert(c.begin(false,++now));for(size_t i=0;i<wire.size();i+=64)assert(c.receive(std::string_view(wire).substr(i,64),now));while(c.state()==ConnectionState::Authenticating)c.poll(++now);return drain(c,now);};
    auto page=request("GET / HTTP/1.1\r\nHost: 192.168.1.174\r\nAccept-Encoding: gzip\r\n\r\n");assert(!body(page,200).empty());
    assert(body(request("GET / HTTP/1.1\r\nHost: attacker.invalid\r\n\r\n"),403).empty());
    auto post=[&](std::string_view origin,std::string_view pw){return "POST /api/v1/login HTTP/1.1\r\nHost: 192.168.1.174\r\nOrigin: "+std::string(origin)+"\r\nContent-Type: application/octet-stream\r\nContent-Length: "+std::to_string(pw.size())+"\r\n\r\n"+std::string(pw);};
    assert(body(request(post("http://attacker.invalid",{})),403).empty());
    auto result=request(post("http://192.168.1.174",{}));auto b=body(result,201);std::string token(b.substr(12,64)),csrf(b.substr(86,64));
    auto get=[&](std::string_view t){return "GET /api/v1/catalog HTTP/1.1\r\nHost: 192.168.1.174\r\nAuthorization: Bearer "+std::string(t)+"\r\n\r\n";};
    assert(body(request(get(token)),200)=="{\"generation\":0}");
    WebRequestSecurity access{false,"192.168.1.174","http://192.168.1.174",token,csrf,true};VerifiedAccess out{};assert(sessions.authorize(access,ApiMethod::Post,now,out)==403);
    auto action=[&](std::string method,std::string path,std::string payload={},std::string origin="http://192.168.1.174",bool proof=true){return method+" "+path+" HTTP/1.1\r\nHost: 192.168.1.174\r\nOrigin: "+origin+"\r\nAuthorization: Bearer "+token+"\r\nX-CSRF-Token: "+(proof?csrf:std::string(64,'0'))+"\r\nContent-Type: application/json\r\nContent-Length: "+std::to_string(payload.size())+"\r\n\r\n"+payload;};
    const std::string communityFile=R"({"name":"Community test","waterTemperature":93,"phases":[{"type":"PRESSURE","target":{"end":9.000,"curve":"INSTANT"},"stopConditions":{"time":30000}}]})";
    assert(body(request(action("POST","/api/v1/wifi/scan",{},"http://attacker.invalid")),403).empty());
    assert(body(request(action("POST","/api/v1/wifi/scan",{},"http://192.168.1.174",false)),403).empty());
    assert(body(request(action("POST","/api/v1/wifi/scan")),202).empty());
    auto preview=request(action("POST","/api/v1/community/preview",communityFile));assert(body(preview,200).find("executable\":false")!=std::string_view::npos&&bank.generation()==0);
    now+=1000000;
    auto converted=request(action("POST","/api/v1/community/convert",communityFile));assert(body(converted,200).find("Community test")!=std::string_view::npos&&bank.generation()==0);
    assert(!body(request(action("POST","/api/v1/profiles/0",std::string(body(converted,200)))),201).empty()&&bank.count()==1);
    assert(!body(request(action("PUT","/api/v1/favorites/1/0/1")),200).empty()&&bank.favorite(0)==1&&bank.generation()==2);
    for(const auto* path:{"/api/v1/select/2/1/1","/api/v1/manual/1/60/20","/api/v1/stop-arm/1/30","/api/v1/wifi/save","/api/v1/wifi/forget","/api/v1/calibration/automated","/api/v1/thermal-preferences","/api/v1/draft-select/1"})assert(body(request(action("POST",path)),403).empty());
    assert(!body(request(action("DELETE","/api/v1/profiles/2/1/1")),200).empty()&&bank.count()==0&&bank.favorite(0)==0);
    c.setInterfaceOnly(false);assert(body(request(get(token)),401).empty());
    result=request(post("http://192.168.1.174",{}));b=body(result,201);token=std::string(b.substr(12,64));csrf=std::string(b.substr(86,64));access.session=token;access.csrf=csrf;
    assert(sessions.authorize(access,ApiMethod::Post,now,out)==0&&out.write);access.origin="http://gaggia.local";assert(sessions.authorize(access,ApiMethod::Post,now,out)==403);
    std::array<char,16384> encoded{};NativeRecipe recipe{};assert(recipe.name.assign("Double",6));recipe.program.count=1;recipe.program.phases[0].end=2;recipe.program.phases[0].stop.timeMs=30000;size_t length=0;assert(NativeProfileJson::encode(recipe,limits,encoded.data(),encoded.size(),length)==NativeJsonResult::Ok);
    const auto create="POST /api/v1/profiles/3 HTTP/1.1\r\nHost: 192.168.1.174\r\nOrigin: http://192.168.1.174\r\nAuthorization: Bearer "+token+"\r\nX-CSRF-Token: "+csrf+"\r\nContent-Type: application/json\r\nContent-Length: "+std::to_string(length)+"\r\n\r\n"+std::string(encoded.data(),length);assert(!body(request(create),201).empty()&&bank.count()==1);
    assert(body(request(get(token)),200).find("generation")!=std::string_view::npos);for(int i=0;i<8;++i)assert(!body(request(post("http://192.168.1.174",{})),201).empty());sessions.setLocalHttpAddress("192.168.1.175");assert(body(request(get(token)),403).empty());
    std::cout<<"Operational HTTP: direct IP, gzip dashboard, passwordless scoped interface session, preview/convert, RAM profile/favorites, scan admission, machine route denial, cross-origin denial, commissioned password-free write admission, IP change revocation passed.\n";
}
#endif
int main(){
#if defined(GAGGIA_OPERATIONAL_HTTP)
    operationalHttpTest();return 0;
#endif
    Entropy e;PasswordRecord record{PasswordRecord::Version,rounds,{},{}};assert(Entropy::read(&e,record.salt.data(),record.salt.size()));record.digest=reference(password,record.salt,rounds);
    WebSessions sessions(sessionPolicy);OwnerLogin<HostHmac> login(sessions,loginPolicy);assert(login.installLocal(record));
    const PhaseLimits limits{12,12,100,200,180000};ProfileLibrary bank(limits);ProfileSelection sel;ProfileApi api(bank,sel,limits,{100,1000000});AuthenticatedProfileApi auth(sessions,api);HeaderAuthenticatedProfileApi headers(auth);Conn c(login,sessions,headers,{1000000,30000000,1000000},Entropy::read,&e);
    const auto get=wire("GET","/api/v1/catalog","");assert(!c.begin(false,0));
    for(size_t split=0;split<=get.size();++split){assert(c.begin(true,1));assert(c.receive(std::string_view(get).substr(0,split),1));if(split<get.size())assert(c.receive(std::string_view(get).substr(split),1));auto r=drain(c,1,1+split%32);assert(body(r,401).empty());}
    assert(c.begin(true,2));c.poll(1000002);auto timeout=drain(c,1000002);assert(body(timeout,408).empty());
    assert(c.begin(true,1000003));assert(c.receive(get,1000003));assert(!c.acknowledge(1,1000003));assert(c.state()==ConnectionState::Closed);
    const auto loginWire=wire("POST","/api/v1/login","Origin: https://gaggia.local\r\nContent-Type: application/octet-stream\r\nContent-Length: "+std::to_string(password.size())+"\r\n",password);
    uint64_t now=1000010;assert(c.begin(true,now));for(char ch:loginWire)assert(c.receive({&ch,1},now));assert(c.state()==ConnectionState::Authenticating);const auto before=HostHmac::calls;c.poll(now);assert(HostHmac::calls-before==128);c.disconnect();assert(c.state()==ConnectionState::Closed);
    ++now;assert(c.begin(true,now));assert(c.receive(loginWire,now));while(c.state()==ConnectionState::Authenticating){auto calls=HostHmac::calls;c.poll(++now);assert(HostHmac::calls-calls<=128);}auto response=drain(c,now,7);auto b=body(response,201);assert(b.size()==152);std::string token(b.substr(12,64)),csrf(b.substr(86,64)); // exact positions verified below
    assert(b=="{\"session\":\""+token+"\",\"csrf\":\""+csrf+"\"}");
    auto authenticated=wire("GET","/api/v1/catalog","Authorization: Bearer "+token+"\r\n");assert(c.begin(true,++now));assert(c.receive(authenticated,now));auto catalog=drain(c,now);assert(body(catalog,200)=="{\"generation\":0}");
    std::array<char,16384> encoded{};NativeRecipe recipe{};assert(recipe.name.assign("Double",6));recipe.program.count=1;recipe.program.phases[0].end=2;recipe.program.phases[0].stop.timeMs=30000;size_t length=0;assert(NativeProfileJson::encode(recipe,limits,encoded.data(),encoded.size(),length)==NativeJsonResult::Ok);
    const auto create=wire("POST","/api/v1/profiles/0","Origin: https://gaggia.local\r\nAuthorization: Bearer "+token+"\r\nX-CSRF-Token: "+csrf+"\r\nContent-Type: application/json\r\nContent-Length: "+std::to_string(length)+"\r\n",{encoded.data(),length});assert(c.begin(true,++now));for(size_t i=0;i<create.size();i+=13)assert(c.receive(std::string_view(create).substr(i,13),now));auto created=drain(c,now);assert(!body(created,201).empty()&&bank.count()==1);
    WebRequestSecurity sec{true,loginPolicy.authority,loginPolicy.origin,token,csrf};VerifiedAccess access{};for(unsigned i=1;i<sessionPolicy.writes;++i)assert(sessions.authorize(sec,ApiMethod::Post,now,access)==0);assert(sessions.authorize(sec,ApiMethod::Post,now,access)==429);auto bad=sec;bad.csrf=std::string_view("invalid");assert(sessions.logout(bad,now)==403);
    auto logout=wire("POST","/api/v1/logout","Authorization: Bearer "+token+"\r\nOrigin: https://gaggia.local\r\nX-CSRF-Token: "+csrf+"\r\n");assert(c.begin(true,++now));assert(c.receive(logout,now));auto lr=drain(c,now);assert(body(lr,204).empty());assert(c.begin(true,++now));assert(c.receive(authenticated,now));auto denied=drain(c,now);assert(body(denied,401).empty());
    // A cancelled or partially transmitted login response must not consume a slot.
    for(unsigned i=0;i<2;++i){assert(c.begin(true,++now));assert(c.receive(loginWire,now));while(c.state()==ConnectionState::Authenticating)c.poll(++now);assert(c.state()==ConnectionState::Sending);if(i==0){auto first=c.outgoing(now);assert(first.find("201 Created")!=std::string_view::npos);assert(c.acknowledge(1,now));c.disconnect();}else{now+=1000000;c.poll(now);}assert(c.state()==ConnectionState::Closed);}
    WebCredentials temp{};for(size_t i=0;i<WebSessions::Capacity;++i)assert(sessions.issueAfterAuthentication(now,true,Entropy::read,&e,temp));assert(!sessions.issueAfterAuthentication(now,true,Entropy::read,&e,temp));sessions.revokeAll();assert(sessions.issueAfterAuthentication(now,false,Entropy::read,&e,temp));WebRequestSecurity readOnly{true,loginPolicy.authority,loginPolicy.origin,temp.session.view(),temp.csrf.view()};assert(sessions.logout(readOnly,now)==204);
    assert(c.begin(true,++now));assert(!c.receive(std::string(1025,'x'),now));auto tooBig=drain(c,now);assert(body(tooBig,413).empty());
    assert(c.begin(true,++now));assert(!c.receive(get+get,now));auto pipelined=drain(c,now);assert(body(pipelined,400).empty());
    assert(c.begin(true,++now));c.poll(now-1);assert(c.state()==ConnectionState::Closed);
    transportTest(c,now+1,get);
    std::cout<<get.size()+1<<" request split/partial response cases; one-byte login intake, bounded KDF, cancellation, session revocation, profile creation, throttled/read-only logout, deadlines, pipelining rejection and TLS admission passed. Connection workspace "<<sizeof(c)<<" bytes on host.\n";
}
