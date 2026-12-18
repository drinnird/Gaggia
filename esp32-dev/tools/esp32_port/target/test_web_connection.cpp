#include "WebTestFixtures.h"
#include "WebTransportPump.h"
using Conn=WebConnection<HostHmac>;
static std::string drain(Conn& c,uint64_t now,size_t max=1024){std::string out;while(c.state()==ConnectionState::Sending){auto s=c.outgoing(now);assert(!s.empty());assert(c.outgoing(now)==s);auto n=std::min(max,s.size());out.append(s.data(),n);assert(c.acknowledge(0,now));assert(c.acknowledge(n,now));}assert(c.state()==ConnectionState::Closed);return out;}
static std::string_view body(const std::string& response,unsigned status){assert(response.find("HTTP/1.1 "+std::to_string(status)+" ")==0);auto sep=response.find("\r\n\r\n");assert(sep!=std::string::npos);auto p=response.find("Content-Length: ");if(status==204){assert(p==std::string::npos&&response.size()==sep+4);}else{assert(p!=std::string::npos);assert(std::stoul(response.substr(p+16))==response.size()-sep-4);}assert(response.find("Cache-Control: no-store\r\n")!=std::string::npos);assert(response.find("Connection: close\r\n")!=std::string::npos);return std::string_view(response).substr(sep+4);}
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
int main(){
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
