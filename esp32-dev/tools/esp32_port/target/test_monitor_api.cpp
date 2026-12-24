#include "WebHeaders.h"
#include <cassert>
#include <atomic>
#include <iostream>
#include <random>
#include <string>
#include <thread>
using namespace gaggia::target;
using M=ApiMethod;
constexpr uint64_t start=1000000;
static SharedTrace<768> recording;
static LiveTelemetry latest{};
static bool liveAvailable=false,summaryAvailable=true;
static bool live(LiveTelemetry& s){if(!liveAvailable)return false;s=latest;return true;}
static bool summary(TraceSummary& s){return summaryAvailable&&recording.summary(s);}
static TraceRead page(uint64_t id,uint64_t ordinal,TracePage& p){return summaryAvailable?recording.page(id,ordinal,p):TraceRead::Busy;}
static LiveTelemetry point(uint64_t id,uint64_t i,bool active=true,bool valid=true){
    LiveTelemetry v{};v.captured=start+id*1000000000ULL+i*200000;v.shotUs=i*200000;v.shotId=id;v.committed=true;v.shotRunning=active;v.shotEnd=active?ShotEnd::Running:ShotEnd::ProfileComplete;v.phase=2;
    v.view.mode=active?MachineMode::Brew:MachineMode::ShotComplete;v.pressureAge=30000;v.tempAge=150000;v.pressure={8.5f,v.captured,valid};v.temperature={93.2f,v.captured,true};v.view.grant={{45,false,true},v.captured,v.captured+5000,true};v.shotAvailable=valid;v.shot.valid=valid;v.shot.flow=2.5f;v.shot.water=29.2f;v.shot.weight=18.1f;return v;
}
struct Entropy {std::mt19937 rng{42};static bool read(void* p,uint8_t* out,size_t n){auto& e=*static_cast<Entropy*>(p);for(size_t i=0;i<n;++i)out[i]=uint8_t(e.rng());return true;}};
static bool runtime(OperationalStatus& s){s={LaunchState::Running,{31,0,0},{EnrollmentState::Configured,EnrollmentFailure::None,true,true},{DurabilityState::Changed,DurabilityState::Uncertain}};return true;}
static void routes(){
    MonitorApi monitor({live,summary,page,nullptr,runtime});constexpr PhaseLimits limits{12,12,100,200,180000};ProfileLibrary bank(limits);ProfileSelection sel;ProfileApi profile(bank,sel,limits,{100,1000000});
    WebSessions sessions({"gaggia.local","https://gaggia.local",100000000000ULL,200000000000ULL,1000000,100});AuthenticatedProfileApi api(sessions,profile,&monitor);HeaderAuthenticatedProfileApi headers(api);Entropy entropy;WebCredentials creds{},writer{};
    assert(sessions.issueAfterAuthentication(1,false,Entropy::read,&entropy,creds));assert(sessions.issueAfterAuthentication(1,true,Entropy::read,&entropy,writer));
    std::string bearer="Bearer "+std::string(creds.session.view()),writeBearer="Bearer "+std::string(writer.session.view());std::array<WebHeader,4> h{{{"Host","gaggia.local"},{"Authorization",bearer},{"Origin","https://gaggia.local"},{"X-CSRF-Token",creds.csrf.view()}}};
    char out[8192]{};uint64_t now=2;auto call=[&](std::string_view path,M method=M::Get,std::string_view body={},size_t capacity=sizeof out){return headers.handle(true,h.data(),h.size(),method,path,body,now,out,capacity);};
    assert(call("/api/v1/shot/1/0").status==404);assert(call("/api/v1/telemetry").status==200&&std::string(out)=="{\"schema\":1,\"fresh\":false}");
    assert(headers.handle(false,h.data(),h.size(),M::Get,"/api/v1/telemetry",{},now,out,sizeof out).status==403);assert(headers.handle(true,h.data(),1,M::Get,"/api/v1/telemetry",{},now,out,sizeof out).status==401);
    assert(call("/api/v1/runtime").status==200&&std::string(out)=="{\"schema\":1,\"launch\":2,\"initialized\":31,\"failed\":0,\"exited\":0,\"enrollment\":3,\"enrollment_failure\":0,\"network_allowed\":true,\"listener_active\":true,\"physical_authority\":false,\"profile_storage\":3,\"settings_storage\":4}");
    assert(call("/api/v1/runtime",M::Get,{},10).status==507&&!out[0]);assert(call("/api/v1/runtime",M::Post).status==403);assert(call("/api/v1/runtime",M::Get,"x").status==400);
    assert(headers.handle(true,h.data(),1,M::Get,"/api/v1/runtime",{},now,out,sizeof out).status==401);
    MonitorApi absent({});assert(absent.handle({M::Get,"/api/v1/runtime",{},{}},{true,true,false,false,false},now,out,sizeof out).status==503);
    auto saved=h;h[2].value="https://evil.test";assert(call("/api/v1/telemetry").status==403);h=saved;
    liveAvailable=true;for(uint64_t i=0;i<150;++i){latest=point(1,i,true,i!=5);assert(recording.consume(latest.captured,latest));}
    latest=point(1,150,false);assert(recording.consume(latest.captured,latest));now=latest.captured;
    auto r=call("/api/v1/telemetry");assert(r.status==200&&r.length==std::strlen(out));std::cout<<out<<'\n';
    r=call("/api/v1/shot");assert(r.status==200);std::cout<<out<<'\n';
    for(uint64_t i=0;i<150;i+=16){r=call("/api/v1/shot/1/"+std::to_string(i));assert(r.status==200&&r.length==std::strlen(out));std::cout<<out<<'\n';}
    // Full and empty pages: exact capacity, terminator and closing suffix
    // truncation, no partial JSON published, and no write beyond capacity.
    for(const char* path:{"/api/v1/shot/1/0","/api/v1/shot/1/150"}){
        const auto full=call(path);assert(full.status==200);
        const std::string expected(out,full.length);
        for(size_t cap:{size_t(1),full.length-2,full.length-1,full.length,full.length+1,full.length+2}){
            std::memset(out,0x5a,sizeof out);const auto result=call(path,M::Get,{},cap);
            if(cap<=full.length)assert(result.status==507&&result.length==0&&out[0]==0);
            else assert(result.status==200&&result.length==full.length&&std::string(out)==expected);
            assert(out[cap]==0x5a);
        }
    }
    std::cout<<"12 exact-fit and truncation checks for full/empty pages passed, with boundary canaries.\n";
    assert(call("/api/v1/shot/1/150").status==200&&std::string(out).find("\"points\":[]")!=std::string::npos);assert(call("/api/v1/shot/1/151").status==409);assert(call("/api/v1/shot/2/0").status==409);
    for(auto bad:{"/api/v1/shot/0/0","/api/v1/shot/01/0","/api/v1/shot/1/00","/api/v1/shot/1/-1","/api/v1/shot/1/","/api/v1/shot/1/0/1","/api/v1/shot/18446744073709551616/0","/api/v1/shot/1/18446744073709551616","/api/v1/shot/1/0?x=1"})assert(call(bad).status==404);
    assert(call("/api/v1/telemetry",M::Get,"x").status==400);assert(call("/api/v1/shot/1/0",M::Get,{},16).status==507&&!out[0]);assert(call("/api/v1/telemetry",M::Post).status==403);
    h[1].value=writeBearer;h[3].value=writer.csrf.view();assert(call("/api/v1/telemetry",M::Post).status==405);assert(call("/api/v1/shot",M::Delete).status==405);assert(bank.count()==0&&bank.generation()==0);assert(call("/api/v1/catalog").status==200);
    summaryAvailable=false;assert(call("/api/v1/shot").status==503&&call("/api/v1/shot/1/0").status==503);summaryAvailable=true;liveAvailable=false;assert(call("/api/v1/telemetry").status==200&&std::string(out)=="{\"schema\":1,\"fresh\":false}");liveAvailable=true;
    now+=500001;assert(call("/api/v1/telemetry").status==200&&std::string(out)=="{\"schema\":1,\"fresh\":false}");
    for(uint64_t i=0;i<800;++i){latest=point(2,i);assert(recording.consume(latest.captured,latest));}now=latest.captured;assert(call("/api/v1/shot/1/0").status==409);assert(call("/api/v1/shot/2/31").status==409);assert(call("/api/v1/shot/2/32").status==200);assert(call("/api/v1/shot/2/800").status==200);sessions.revokeAll();assert(call("/api/v1/shot").status==401);
    std::cout<<"Authenticated monitor routes, exact cursors, 150 ordered points, stale and missing snapshots, overwritten and replaced shots, bounded response, read-only operation and revocation passed.\n";
}
static void concurrency(){
    SharedTrace<64> trace;std::atomic<bool> done{false};std::atomic<unsigned> reads{0},writes{0};
    std::thread reader([&](){do{TraceSummary s{};if(trace.summary(s)&&s.id){TracePage p{};auto result=trace.page(s.id,s.discarded,p);if(result==TraceRead::Ok){assert(p.summary.id==s.id&&p.first==s.discarded&&p.count<=16);for(size_t i=1;i<p.count;++i)assert(p.points[i].elapsedUs>p.points[i-1].elapsedUs);++reads;}}std::this_thread::yield();}while(!done.load()||reads.load()==0);});
    for(uint64_t i=0;i<20000;++i){auto v=point(1,i);if(trace.consume(v.captured,v))++writes;if(i%16==0)std::this_thread::yield();}done=true;reader.join();assert(writes&&reads);
    TraceSummary s{};assert(trace.summary(s)&&s.id==1&&s.count==64);std::cout<<"20000 concurrent publication attempts; "<<writes.load()<<" acquired writer snapshots, "<<reads.load()<<" coherent page copies; no waiting or controller coupling.\n";
}
static void writerChecks(){
    char b[12];std::memset(b,0x5a,sizeof b);BoundedTextWriter w{b,11};w.append("100%");w.format("%s:%u","x",2u);assert(w.ok&&w.pos==7&&std::string(b)=="100%x:2"&&b[11]==0x5a);w.append("long");assert(!w.ok&&!b[0]&&b[11]==0x5a);w.format("%d",9);assert(!b[0]);BoundedTextWriter no{nullptr,0};no.append("x");assert(!no.ok);BoundedTextWriter zero{b,0};b[0]='z';zero.format("%d",1);assert(!zero.ok&&b[0]=='z');
    std::cout<<"Shared response writer literal percent, exact terminator, sticky failure, null and zero-capacity passed.\n";
}
static void selectionMetadata(){
    constexpr PhaseLimits limits{12,12,100,200,180000};ProfileLibrary bank(limits);ProfileName name{};
    const char label[]="Cafe \"special\"";assert(name.assign(label,sizeof(label)-1));Program program{};program.count=1;program.phases[0].end=2;program.phases[0].stop.timeMs=500;
    uint32_t id=0;assert(bank.create(0,name,program,id)==ProfileResult::Ok);MonitorApi monitor({live,summary,page,nullptr,runtime},&bank);
    latest=point(1,0,false);latest.selectedId=id;latest.selectedRevision=1;liveAvailable=true;char out[8192]{};
    auto get=[&](size_t cap=8192){return monitor.handle({M::Get,"/api/v1/telemetry",{},{}},{true,true,false,false,false},latest.captured,out,cap);};
    const auto reply=get();assert(reply.status==200);const std::string doc(out);assert(doc.find("\"selected_id\":1,\"selected_revision\":1,\"selected_name\":\"Cafe \\\"special\\\"\"")!=std::string::npos);
    assert(get(reply.length).status==507&&!out[0]);assert(get(reply.length+1).status==200&&std::string(out)==doc);
    latest.selectedRevision=2;assert(get().status==200&&std::string(out).find("library changed")!=std::string::npos);
    latest.selectedId=0;latest.selectedRevision=0;latest.selectedManual=true;assert(get().status==200&&std::string(out).find("Manual brew")!=std::string::npos);
    latest.selectedManual=false;latest.selectedRevision=1;latest.temporaryConsumed=true;assert(get().status==200&&std::string(out).find("\"selected_name\":\"\"")!=std::string::npos);
    std::cout<<"Selection metadata, escaped profile name, exact revision, manual and consumed temporary state, bounded response passed.\n";
}
int main(){writerChecks();routes();concurrency();selectionMetadata();}
