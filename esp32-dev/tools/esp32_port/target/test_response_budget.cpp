#include "WebTestFixtures.h"
#include "WebConnection.h"
using Conn=WebConnection<HostHmac>;
constexpr VerifiedAccess full{true,true,true,true,true};
constexpr PhaseLimits limits{12,12,100,200,180000,85,98};
constexpr Gen3ScreenPolicy screening{80000,100000,12000,8000,180000,200000,100000,30000,5000};
using M=ApiMethod;
static bool summary(TraceSummary& s){s.id=UINT64_MAX;s.count=16;s.discarded=UINT64_MAX-16;s.elapsedUs=UINT64_MAX;s.missedSlots=UINT64_MAX;s.end=ShotEnd::ProfileComplete;s.finalEstimateAvailable=true;s.finalWeight=-1000000;s.finalWater=1000000;return true;}
static TraceRead page(uint64_t id,uint64_t ordinal,TracePage& p){summary(p.summary);p.first=ordinal;p.count=16;assert(id==p.summary.id);for(auto& point:p.points){point.elapsedUs=UINT64_MAX;point.pressure=-1000000;point.temp=-1000000;point.flow=1000000;point.weight=-1000000;point.water=1000000;point.pump=100;point.phase=254;point.flags=TracePressure|TraceTemp|TraceEstimate|TraceDemand|TraceGap|TraceHeatKnown|TraceHeatOn;}return TraceRead::Ok;}
int main(){
    static_assert(HttpRequestFrame::MaxBody==16384&&HttpRequestFrame::MaxWire==20480,"Never shrink input envelope");
    static_assert(Conn::ResponseCapacity==9600);
    static_assert(Conn::ResponseCapacity>=NativeProfileJson::MaxEncodedBytes+256);
    ProfileLibrary bank(limits);ProfileSelection sel;ProfileApi profile(bank,sel,limits,{100,1000000});CommunityPreviewApi preview(screening),refPreview(screening);MonitorApi monitor({nullptr,summary,page});
    Entropy e;WebSessions sessions(sessionPolicy);OwnerLogin<HostHmac> login(sessions,loginPolicy);AuthenticatedProfileApi auth(sessions,profile,&monitor,&preview);HeaderAuthenticatedProfileApi headers(auth);Conn conn(login,sessions,headers,{1000000,30000000,1000000},Entropy::read,&e);
    NativeRecipe recipe{};std::string name;for(size_t i=0;i<ProfileName::Capacity;++i)name+=i%2?'\\':'"';assert(recipe.name.assign(name.data(),name.size()));
    auto& p=recipe.program;p.count=Program::Capacity;p.temperatureC=93.12345f;p.stop={180000,99.12345f,199.12345f};
    for(auto& x:p.phases){x.meta.pressureMode=true;x.meta.preinfusionTarget=9.123456f;x.meta.multiFlowStart=8.123456f;x.meta.transitionFlowStart=7.123456f;x.start=1.234567f;x.end=9.123456f;x.restriction=3.123456f;x.curve=Curve::EaseInOut;x.transitionMs=180000;x.stop={180000,10.12345f,1.234567f,5.123456f,1.234567f,99.12345f,199.12345f};x.temperatureC=94.12345f;}
    std::array<char,16384> old{};std::array<char,Conn::ResponseCapacity+1> small{};size_t a=0,b=0;
    assert(NativeProfileJson::encode(recipe,limits,old.data(),old.size(),a)==NativeJsonResult::Ok);
    assert(NativeProfileJson::encode(recipe.name,recipe.program,limits,small.data(),Conn::ResponseCapacity,b)==NativeJsonResult::Ok&&a==b&&!std::memcmp(old.data(),small.data(),a));
    const std::string canonical(old.data(),a);NativeRecipe round{};assert(NativeProfileJson::decode(canonical.data(),canonical.size(),limits,round)==NativeJsonResult::Ok);
    const size_t nativeLength=a;for(unsigned i=0;i<8;++i){uint32_t id=0;assert(bank.create(bank.generation(),recipe.name,p,id)==ProfileResult::Ok);}
    auto compare=[&](auto& api,ProfileApiRequest req,uint64_t now,size_t limit){small.fill('Z');auto x=api.handle(req,full,now,old.data(),old.size());auto y=api.handle(req,full,now,small.data(),Conn::ResponseCapacity);assert(x.status==200&&y.status==200&&x.length==y.length&&x.length<=limit&&!std::memcmp(old.data(),small.data(),x.length)&&small.back()=='Z');return x.length;};
    auto catalog=compare(profile,{M::Get,"/api/v1/catalog/8/0",{},{}},0,ProfileApi::MaxCatalogReplyBytes);
    assert(compare(profile,{M::Get,"/api/v1/profiles/8/1/1",{},{}},0,NativeProfileJson::MaxEncodedBytes)==nativeLength);
    auto trace=compare(monitor,{M::Get,"/api/v1/shot/18446744073709551615/18446744073709551599",{},{}},0,MonitorApi::MaxReplyBytes);
    compare(monitor,{M::Get,"/api/v1/shot",{},{}},0,MonitorApi::MaxReplyBytes);compare(monitor,{M::Get,"/api/v1/telemetry",{},{}},0,MonitorApi::MaxReplyBytes);
    std::string token="2."+std::string(62,'1');assert(token.size()==Gen3ProfilePreview::MaxNumberToken);
    std::string source="{\"name\":\"maximum\",\"waterTemperature\":"+token+",\"phases\":[";
    for(size_t i=0;i<Gen3Preview::Capacity;++i){if(i)source+=',';source+="{\"type\":\"PRESSURE\",\"skip\":false,\"target\":{\"start\":"+token+",\"end\":"+token+",\"curve\":\"EASE_IN_OUT\"}}";}source+="]}";source.resize(16384,' ');
    const auto original=refPreview.handle({M::Post,CommunityPreviewApi::Path,"application/json",source},full,0,old.data(),old.size());assert(original.status==200&&original.length<=CommunityPreviewApi::MaxReplyBytes);
    auto expected=std::string(old.data(),original.length);assert(expected.find(token)!=std::string::npos);
    WebCredentials c{};assert(sessions.issueAfterAuthentication(1,true,Entropy::read,&e,c));std::string security="Origin: https://gaggia.local\r\nAuthorization: Bearer "+std::string(c.session.view())+"\r\nX-CSRF-Token: "+std::string(c.csrf.view())+"\r\nContent-Type: application/json\r\nContent-Length: 16384\r\n";
    const auto request=wire("POST",CommunityPreviewApi::Path,security,source);assert(conn.begin(true,2));for(size_t i=0;i<request.size();i+=Conn::Chunk)assert(conn.receive(std::string_view(request).substr(i,Conn::Chunk),2));
    std::string reply;while(conn.state()==ConnectionState::Sending){auto chunk=conn.outgoing(2);assert(!chunk.empty()&&conn.outgoing(2).data()==chunk.data());const auto n=std::min<size_t>(chunk.size(),97);reply.append(chunk.data(),n);assert(conn.acknowledge(n,2));}
    assert(conn.state()==ConnectionState::Closed&&reply.find("HTTP/1.1 200 ")==0&&reply.substr(reply.find("\r\n\r\n")+4)==expected);
    assert(bank.count()==8&&bank.generation()==8);
    std::cout<<"Response budget "<<Conn::ResponseCapacity<<" bytes; native "<<nativeLength<<", catalog "<<catalog<<", trace "<<trace<<", maximal-token community "<<original.length<<" bytes; unchanged full 16384-byte request and identical response through fragmented transport. Host connection sizeof="<<sizeof(conn)<<" bytes.\n";
}
