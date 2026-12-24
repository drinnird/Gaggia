#include "ProfileApi.h"
#include "../host/legacy_hmi/HmiSelectionBridge.h"
#include "CommunityPreviewApi.h"
#include "ShadowTransaction.h"
#include <cassert>
#include <iostream>
#include <string>
#include <random>
#include <vector>
#include <tuple>
using namespace gaggia::target;
constexpr PhaseLimits limits{12,12,100,200,180000};
constexpr VerifiedAccess full{true,true,true,true,true};
constexpr VerifiedAccess readOnly{true,true,false,false,false};
using M=ApiMethod;
struct Fixture {
    ProfileLibrary bank{limits};ProfileSelection selection;ProfileApi api;
    std::array<char,16384> out{};uint64_t now=0;std::string result;
    explicit Fixture(ProfileApiBudget budget={10000,1000000}):api(bank,selection,limits,budget){}
    unsigned call(M m,std::string_view path,std::string_view body={},VerifiedAccess auth=full,size_t cap=16384,std::string_view type="application/json"){
        auto r=api.handle({m,path,type,body},auth,now,out.data(),cap);assert(r.length<=cap);result.assign(out.data(),r.length);return r.status;
    }
};
static std::string recipe(float flow=2){NativeRecipe r{};const std::string name=u8"Caf\u00e9 \"double\" \\ <script>";assert(r.name.assign(name.data(),name.size()));r.program.count=1;r.program.phases[0].end=flow;r.program.phases[0].stop.timeMs=30000;
    std::array<char,16384> out{};size_t n=0;assert(NativeProfileJson::encode(r,limits,out.data(),out.size(),n)==NativeJsonResult::Ok);return {out.data(),n};}
static void apiTests(){
    Fixture f;auto a=recipe(),b=recipe(3);assert(f.call(M::Get,"/api/v1/catalog",{},readOnly)==200&&f.result=="{\"generation\":0}");
    for(unsigned mask=0;mask<31;++mask){VerifiedAccess v{bool(mask&1),bool(mask&2),bool(mask&4),bool(mask&8),bool(mask&16)};unsigned s=f.call(M::Post,"/api/v1/profiles/0",a,v);assert(s==((mask&1)?403:401)&&!f.bank.count());}
    assert(f.call(M::Post,"/api/v1/profiles/0",a,full,255)==507&&!f.bank.count());
    assert(f.call(M::Post,"/api/v1/profiles/0",a,full,16384,"text/plain")==415&&!f.bank.count());
    assert(f.call(M::Post,"/api/v1/profiles/0",std::string(16385,' '))==413&&!f.bank.count());
    assert(f.call(M::Post,"/api/v1/profiles/0",{})==400);
    assert(f.call(M::Post,"/api/v1/profiles/0","{}") ==400&&!f.bank.count());
    assert(f.call(M::Post,"/api/v1/profiles/0",a)==201&&f.bank.count()==1&&f.bank.generation()==1);
    assert(f.result=="{\"generation\":1,\"id\":1,\"revision\":1}");
    assert(f.call(M::Get,"/api/v1/catalog/1/0",{},readOnly)==200);std::cout<<"CATALOG "<<f.result<<"\n";
    assert(f.call(M::Get,"/api/v1/catalog/1/0",{},readOnly,1)==507&&f.result.empty());
    assert(f.call(M::Get,"/api/v1/catalog/0/0")==409);
    assert(f.call(M::Get,"/api/v1/catalog/1/2")==400);
    assert(f.call(M::Get,"/api/v1/profiles/1/1/1",{},readOnly)==200&&f.result==a);
    assert(f.call(M::Put,"/api/v1/profiles/1/1/1",b)==200&&f.bank.find(1)->revision==2);
    assert(f.call(M::Put,"/api/v1/profiles/1/1/1",b)==409&&f.bank.generation()==2);
    assert(f.call(M::Get,"/api/v1/profiles/2/1/1")==409);
    assert(f.call(M::Put,"/api/v1/favorites/2/0/1")==200&&f.bank.favorite(0)==1&&f.bank.generation()==3);
    assert(f.call(M::Put,"/api/v1/favorites/3/0/1")==200&&f.bank.generation()==3);
    assert(f.call(M::Put,"/api/v1/favorites/3/5/1")==400);
    assert(f.call(M::Get,"/api/v1/catalog",a)==400);
    assert(f.call(M::Delete,"/api/v1/catalog")==405);
    for(auto p:{"/api/v1/profiles/03","/api/v1/profiles/4294967296","/api/v1/profiles/+3","/api/v1/profiles/3/","/api/v1/profiles//3","/api/v1/profiles/3?x=1","/api/v1/profiles/%33","/api/v1/../profiles/3","/api/v1/profiles/3/1/2/4","/api/v1/profiles/-1","/api/v1/start","/api/v1/pump"})assert(f.call(M::Post,p,a)==404);
    assert(f.call(M::Post,std::string(129,'x'),a)==414);
    std::string nul="/api/v1/profiles/3";nul.push_back('\0');assert(f.call(M::Post,nul,a)==404);
    assert(f.call(M::Delete,"/api/v1/profiles/3/1/2",{},full,255)==507&&f.bank.count()==1);
    assert(f.call(M::Delete,"/api/v1/profiles/3/1/2")==200&&!f.bank.count()&&!f.bank.favorite(0));
    // Arbitrary paths/methods must never mutate the bank. A non-route prefix
    // makes the expected outcome independent of RNG distribution.
    std::mt19937 rng(271);for(unsigned i=0;i<10000;++i){std::string path="/invalid/";for(unsigned j=0,n=rng()%100;j<n;++j)path.push_back(char(rng()%256));assert(f.call(static_cast<M>(rng()%5),path,a)==404);assert(f.bank.generation()==4);}
    std::cout<<"31 authorization combinations, CRUD/export/favorites/pagination, stale generations, body/path/capacity checks, 10000 invalid route tests passed.\n";
}
static void budgets(){
    Fixture f({2,100});auto a=recipe();assert(f.call(M::Post,"/api/v1/profiles/0","{}") ==400);assert(f.call(M::Post,"/api/v1/profiles/0",a)==201);assert(f.call(M::Post,"/api/v1/profiles/1",a)==429);
    f.now=99;assert(f.call(M::Post,"/api/v1/profiles/1",a)==429);assert(f.call(M::Get,"/api/v1/catalog")==200);
    f.now=100;assert(f.call(M::Post,"/api/v1/profiles/1",a)==201);f.now=99;assert(f.call(M::Post,"/api/v1/profiles/2",a)==503&&f.bank.count()==2);
    Fixture disabled({0,100});assert(disabled.call(M::Post,"/api/v1/profiles/0",a)==503&&!disabled.bank.count());
    std::cout<<"Write-budget exhaustion, monotonic clock and disabled policy tests passed.\n";
}
static void selection(){
    Fixture f;auto a=recipe(),b=recipe(3);assert(f.call(M::Post,"/api/v1/profiles/0",a)==201);
    MachineSettings settings{{1,170,-.2f,12,150000,30000,20000,20000,180000000},{60,.27f,-.2f,12},50000,120000,limits,{93,140,11,2,3,100,2,4,true,true,200000},{3000000,8000000,1000000,85,4},50000};
    MachineShadow machine(settings); // startup: rejection without energizing anything
    for(unsigned i=0;i<1000;++i){const auto gen=f.bank.generation(),rev=f.bank.find(1)->revision;const auto select="/api/v1/select/"+std::to_string(gen)+"/1/"+std::to_string(rev);const auto receipt="/api/v1/selection/"+std::to_string(i+1);
        assert(f.call(M::Post,select)==202);assert(f.call(M::Post,select)==409);assert(f.call(M::Get,receipt,{},readOnly)==200&&f.result.find("pending")!=std::string::npos);
        assert(f.call(M::Put,"/api/v1/profiles/"+std::to_string(gen)+"/1/"+std::to_string(rev),b)==200);
        f.api.pollSelection();assert(f.selection.consume(machine,{}));assert(f.call(M::Get,receipt,{},readOnly)==200&&f.result.find("\"revision\":"+std::to_string(rev)+",")!=std::string::npos&&f.result.find("busy")!=std::string::npos);
    }
    std::cout<<"1000 selection receipt exchanges, concurrent-revision isolation, pending-request rejection, startup rejection and implicit authenticated receipt collection passed.\n";
}

static void hmiIntegration(){
    LegacyHmiInput decoder;uint64_t now=2000000;
    auto frame=[&](std::initializer_list<uint8_t> bytes){HmiEvent result{};unsigned count=0;for(auto b:bytes){auto e=decoder.byte(now++,b);if(e.kind!=HmiKind::None){result=e;++count;}}assert(count<=1);return result;};
    for(unsigned i=0;i<16;++i){auto e=frame({0x23,2,0x50,uint8_t(i)});assert(e.kind==HmiKind::Page&&e.value==i);}
    for(unsigned i:{1u,2u,3u,4u,6u,7u,8u,9u,10u}){auto e=frame({0x23,2,0x54,uint8_t(i)});assert(e.kind==HmiKind::Trigger&&e.value==i);}
    assert(frame({0x66,9,255,255,255}).kind==HmiKind::Page);
    auto numeric=frame({0x71,255,255,255,255,255,255,255});assert(numeric.kind==HmiKind::Number&&numeric.value==UINT32_MAX);
    assert(frame({0x70,0x23,2,0x54,7,255,255,255}).kind==HmiKind::None);
    assert(frame({0x71,0x23,2,0x54,7,255,255,255}).kind==HmiKind::Number);
    assert(frame({0x23,3,0x54,7}).kind==HmiKind::None);
    assert(frame({0x23,2}).kind==HmiKind::None);now+=100001;assert(frame({0x23,2,0x50,0}).kind==HmiKind::Page);
    // Exhaust every byte-valued action across the HMI page domain. Reject
    // invalid context before sending even one byte. UINT32_MAX is the
    // adapter's unpublished-generation sentinel.
    unsigned queryCases=0;
    for(unsigned action=0;action<256;++action)for(int page=-1;page<=16;++page){
        HmiFavoriteQuery candidate;const auto a=static_cast<HmiAction>(action);
        const bool expected=(action==0&&page==0)||((action==2||action==3)&&page==3)||((action==1||action==4)&&page==7)||((action==5||action==6)&&(page==1||page==2||page==12));
        assert(candidate.trigger(now,1,page,now,a)==expected);
        assert(candidate.outstanding()==expected);++queryCases;
    }
    HmiFavoriteQuery q;FavoriteIntent intent{};assert(!q.trigger(now,UINT32_MAX,0,now));assert(!q.trigger(now,1,-1,now));
    std::cout<<queryCases<<" HMI action/page combinations and unavailable generation rejected or admitted as expected.\n";
assert(!q.trigger(now,1,0,now-HmiFavoriteQuery::MaxPageAge-1));
    assert(q.trigger(now,3,0,now));assert(!q.trigger(now,3,0,now));assert(!q.number(now,1,intent));
    std::vector<uint8_t> wire;auto write=[&](const uint8_t* p,size_t n){const size_t count=std::min<size_t>(n,2);wire.insert(wire.end(),p,p+count);return count;};
    while(q.sending()){assert(q.send(++now,write));}
    const std::vector<uint8_t> expected={'g','e','t',' ','p','I','d',255,255,255};assert(wire==expected);
    assert(q.number(now+1,5,intent)&&intent.generation==3&&intent.slot==4);assert(!q.number(now+2,1,intent));
    assert(q.trigger(now,3,0,now));while(q.sending())q.send(++now,write);q.tick(now+HmiFavoriteQuery::Timeout+1);assert(!q.number(now+HmiFavoriteQuery::Timeout+2,1,intent));assert(!q.trigger(now+HmiFavoriteQuery::Timeout+3,3,0,now));q.reset();
    assert(q.trigger(now,3,0,now));while(q.sending())q.send(++now,write);assert(!q.number(now,6,intent));assert(!q.trigger(now,3,0,now));q.reset();
    assert(q.trigger(now,3,0,now));while(q.sending())q.send(++now,write);q.pageChanged(1);assert(!q.number(now,1,intent));q.reset();
    assert(q.trigger(now,3,0,now));q.pageChanged(1);assert(!q.send(now,write));assert(!q.number(now,1,intent));q.reset();
    Fixture f;assert(f.call(M::Post,"/api/v1/profiles/0",recipe())==201);assert(f.call(M::Put,"/api/v1/favorites/1/0/1")==200);HmiSelectionBridge bridge;HmiSelectionStatus out{};
    bridge.poll(10,f.api,f.bank.generation());assert(bridge.generation()==2);
    HmiFavoriteLabels labels{};assert(bridge.takeLabels(labels)&&labels.generation==2);assert(!bridge.takeLabels(labels));
    auto labelBatch=hmiFavoriteBatch(labels);assert(labelBatch.size>0&&labelBatch.size<=256);
    std::string labelWire(reinterpret_cast<const char*>(labelBatch.bytes.data()),labelBatch.size);
    assert(labelWire.find("home.qPf1.txt=\"Profile 1\"")!=std::string::npos&&labelWire.find("home.qPf5.txt=\"Empty\"")!=std::string::npos);
    labels.names[0][0]='"';assert(!hmiFavoriteBatch(labels).size);
    for(auto admission:{ProfileResult::Ok,ProfileResult::Busy,ProfileResult::Conflict,ProfileResult::Missing}){
        auto batch=hmiSelectionNotice({admission,{1,{1,1},SelectionResult::Applied,false}});
        std::string text(reinterpret_cast<const char*>(batch.bytes.data()),batch.size);assert(text.find("page popupMSG")!=std::string::npos);assert((text.find("Profile selected")!=std::string::npos)==(admission==ProfileResult::Ok));
    }
    assert(bridge.submit({1,0,10,HmiAction::SelectFavorite,0,{},0,{},0}));assert(!bridge.submit({2,0,10,HmiAction::SelectFavorite,0,{},0,{},0}));bridge.poll(11,f.api,2);assert(bridge.take(out)&&out.admission==ProfileResult::Conflict&&!out.receipt.ticket);
    assert(bridge.submit({2,4,11,HmiAction::SelectFavorite,0,{},0,{},0}));bridge.poll(12,f.api,2);assert(bridge.take(out)&&out.admission==ProfileResult::Missing);
    assert(bridge.submit({2,0,12,HmiAction::SelectFavorite,0,{},0,{},0}));bridge.poll(500013,f.api,2);assert(bridge.take(out)&&out.admission==ProfileResult::Conflict);
    assert(f.call(M::Post,"/api/v1/select/2/1/1")==202);assert(bridge.submit({2,0,500014,HmiAction::SelectFavorite,0,{},0,{},0}));bridge.poll(500015,f.api,2);assert(bridge.take(out)&&out.admission==ProfileResult::Busy);
    MachineSettings settings{{1,170,-.2f,12,150000,30000,20000,20000,180000000},{60,.27f,-.2f,12},50000,120000,limits,{93,140,11,2,3,100,2,4,true,true,200000},{3000000,8000000,1000000,85,4},50000};MachineShadow machine(settings);
    assert(f.selection.consume(machine,{}));assert(f.call(M::Get,"/api/v1/selection/1")==200&&f.result.find("busy")!=std::string::npos);
    assert(bridge.submit({2,0,500016,HmiAction::SelectFavorite,0,{},0,{},0}));bridge.poll(500017,f.api,2);assert(f.call(M::Post,"/api/v1/select/2/1/1")==409);assert(f.selection.consume(machine,{}));bridge.poll(500018,f.api,2);assert(bridge.take(out)&&out.admission==ProfileResult::Ok&&out.receipt.result==SelectionResult::Busy&&out.receipt.ticket==2);
    assert(f.call(M::Get,"/api/v1/selection/2")==404);assert(f.call(M::Get,"/api/v1/selection/1")==200);
    std::cout<<"Legacy HMI 16 page reports, nine trigger IDs, fragmented numeric replies, stale and malformed replies, safe favorite label projection and receipt framing, page-change invalidation, service ownership, web/local conflict and independent receipts passed.\n";
}
static void integrated(){
    using namespace gaggia::control;
    using namespace gaggia::simulation;
    for(unsigned rate:{50u,60u,100u,120u}){
        Fixture f;NativeRecipe v{};auto a=recipe();assert(NativeProfileJson::decode(a.data(),a.size(),limits,v)==NativeJsonResult::Ok);
        v.program.phases[0].stop.timeMs=500;size_t n=0;std::array<char,16384> text{};assert(NativeProfileJson::encode(v,limits,text.data(),text.size(),n)==NativeJsonResult::Ok);
        assert(f.call(M::Post,"/api/v1/profiles/0",{text.data(),n})==201);
        MachineSettings settings{{1,170,-.2f,12,150000,30000,20000,20000,180000000},{rate==50||rate==100?50u:60u,.27f,-.2f,12},50000,120000,limits,{93,140,11,2,3,100,2,4,true,true,200000},{3000000,8000000,1000000,85,4},50000};
        MachineShadow m(settings);assert(m.selectManual(2,0));LineTiming t{};assert(timingFor(rate,t));ShadowPump pump;assert(pump.reset(0));uint64_t now=0;for(int i=0;i<33;++i){now+=t.nominalUs;pump.edge(now,[](uint64_t){return true;});}
        uint64_t edge=now+t.nominalUs,alarm=UINT64_MAX,ctl=now;bool brew=false;
        auto step=[&](){now=std::min({edge,alarm,ctl});if(now==alarm){pump.expired(now);alarm=UINT64_MAX;}if(now==edge){pump.edge(now,[](uint64_t){return true;});if(pump.stats().pending)alarm=now+t.gateUs;edge+=t.nominalUs;}if(now==ctl){MachineInput in{{93,now,true},{3,now,true},brew?Selection::Brew:Selection::None,brew,false};f.selection.consume(m,in,now);ShadowTransaction plan(now,pump.stats());m.tick(now,in,plan);assert(plan.commit(now,20000,pump));ctl+=5000;}assert(pump.stats().fault==ShadowFault::None);f.now=now;f.api.pollSelection();};
        auto until=[&](MachineMode mode,uint64_t span){uint64_t end=now+span;while(m.view().mode!=mode&&now<end)step();assert(m.view().mode==mode);};
        until(MachineMode::Idle,100000);
        assert(f.call(M::Put,"/api/v1/favorites/1/0/1")==200);HmiSelectionBridge hmi;hmi.poll(now,f.api,f.bank.generation());assert(hmi.submit({hmi.generation(),0,now,HmiAction::SelectFavorite,0,{},0,{},0}));hmi.poll(now,f.api,f.bank.generation());for(int i=0;i<20;++i)step();hmi.poll(now,f.api,f.bank.generation());HmiSelectionStatus hr{};assert(hmi.take(hr)&&hr.receipt.result==SelectionResult::Applied&&hr.receipt.recipe.id==1);assert(f.call(M::Get,"/api/v1/selection/1")==404);
        brew=true;until(MachineMode::Brew,100000);auto start=now;
        v.program.phases[0].stop.timeMs=1500;assert(NativeProfileJson::encode(v,limits,text.data(),text.size(),n)==NativeJsonResult::Ok);assert(f.call(M::Put,"/api/v1/profiles/2/1/1",{text.data(),n})==200);
        assert(f.call(M::Post,"/api/v1/select/3/1/2")==202);for(int i=0;i<20;++i){step();}assert(f.call(M::Get,"/api/v1/selection/2")==200&&f.result.find("busy")!=std::string::npos);
        until(MachineMode::ShotComplete,2000000);assert(now-start>=500000&&now-start<550000);
        brew=false;until(MachineMode::Idle,100000);assert(f.call(M::Post,"/api/v1/select/3/1/2")==202);for(int i=0;i<20;++i){step();}assert(f.call(M::Get,"/api/v1/selection/3")==200&&f.result.find("applied")!=std::string::npos);
        brew=true;until(MachineMode::Brew,100000);start=now;until(MachineMode::ShotComplete,2000000);assert(now-start>=1500000&&now-start<1550000);
        brew=false;until(MachineMode::Idle,100000);
        // Manual modes are selections only: no demand before local switch activation.
        assert(f.call(M::Post,"/api/v1/manual/1/60/20",{},readOnly)==403);
        for(auto path:{"/api/v1/manual/2/60/20","/api/v1/manual/1/0/20","/api/v1/manual/0/121/60","/api/v1/stop-arm/3/40","/api/v1/stop-arm/1/181","/api/v1/stop-arm/2/201"})assert(f.call(M::Post,path)==400);
        assert(f.call(M::Post,"/api/v1/manual/1/60/20")==202);
        assert(f.call(M::Post,"/api/v1/stop-arm/1/2")==409);
        for(int i=0;i<20;++i){step();}assert(f.call(M::Get,"/api/v1/selection/4")==200&&f.result.find("applied")!=std::string::npos&&m.manualSelected());
        assert(m.view().mode==MachineMode::Idle&&m.view().grant.demand.pump==0);
        assert(f.call(M::Post,"/api/v1/stop-arm/1/2")==202);
        for(int i=0;i<20;++i){step();}assert(f.call(M::Get,"/api/v1/selection/5")==200&&f.result.find("applied")!=std::string::npos);
        brew=true;until(MachineMode::Brew,100000);start=now;until(MachineMode::ShotComplete,3000000);assert(now-start>=2000000&&now-start<2050000);
        for(int i=0;i<50;++i){step();}assert(m.view().mode==MachineMode::ShotComplete&&m.view().grant.demand.pump==0);
        brew=false;until(MachineMode::Idle,100000);
        assert(f.call(M::Post,"/api/v1/manual/0/20/60")==202);for(int i=0;i<20;++i){step();}assert(f.call(M::Get,"/api/v1/selection/6")==200&&f.result.find("applied")!=std::string::npos);
        assert(f.call(M::Post,"/api/v1/stop-arm/2/5")==202);for(int i=0;i<20;++i){step();}assert(f.call(M::Get,"/api/v1/selection/7")==200&&f.result.find("applied")!=std::string::npos);
        brew=true;until(MachineMode::Brew,100000);until(MachineMode::ShotComplete,10000000);assert(m.view().grant.demand.pump==0);
        brew=false;until(MachineMode::Idle,100000);
        // A stale request is rejected even when the controller is idle.
        assert(f.call(M::Post,"/api/v1/stop-arm/1/2")==202);assert(f.selection.consume(m,{},now+500001));
        assert(f.call(M::Get,"/api/v1/selection/8")==200&&f.result.find("invalid")!=std::string::npos);
    }
    std::cout<<"4 end-to-end API selection and active-shot edit-isolation extraction pairs passed across all four zero-cross rates.\n";
    std::cout<<"4 manual-pressure/time-stop and 4 manual-flow/volume-stop API/controller workflows passed; no remote start, held-switch restart or stale stop arm.\n";
}

// Virtual workload isolation: compare complete logical output sequences with
// identical time/sensor inputs, not physical ESP32 scheduling evidence.
using WorkObservation=std::tuple<uint64_t,unsigned,unsigned,float,bool,bool,bool,bool,uint64_t,uint64_t,uint64_t,uint64_t>;
static std::vector<WorkObservation> workload(unsigned rate,bool busy){
    using namespace gaggia::control;using namespace gaggia::simulation;
    Fixture f;const auto original=recipe(),edited=recipe(3);assert(f.call(M::Post,"/api/v1/profiles/0",original)==201);
    CommunityPreviewApi community({80000,100000,12000,8000,180000,200000,100000,30000,5000});
    std::string document="{\"name\":\"32 phase preview\",\"waterTemperature\":93,\"phases\":[";for(unsigned i=0;i<32;++i){if(i)document+=',';document+=R"({"type":"PRESSURE","target":{"end":9,"curve":"INSTANT"},"stopConditions":{"time":30000}})";}document+="]}";document.resize(16384,' ');uint64_t nextPreview=0;unsigned previews=0;
    MachineSettings settings{{1,170,-.2f,12,150000,30000,20000,20000,180000000},{rate==50||rate==100?50u:60u,.27f,-.2f,12},50000,120000,limits,{93,140,11,2,3,100,2,4,true,true,200000},{3000000,8000000,1000000,85,4},50000};
    MachineShadow m(settings);assert(m.selectManual(2,0));LineTiming t{};assert(timingFor(rate,t));ShadowPump pump;assert(pump.reset(0));uint64_t now=0;for(int i=0;i<33;++i){now+=t.nominalUs;pump.edge(now,[](uint64_t){return true;});}
    uint64_t edge=now+t.nominalUs,alarm=UINT64_MAX,ctl=now,nextWork=0;bool brew=false;std::vector<WorkObservation> trace;unsigned work=0;uint32_t ticket=1;bool pending=false;
    auto step=[&](){now=std::min({edge,alarm,ctl});if(now==alarm){pump.expired(now);alarm=UINT64_MAX;}if(now==edge){pump.edge(now,[](uint64_t){return true;});if(pump.stats().pending)alarm=now+t.gateUs;edge+=t.nominalUs;}if(now==ctl){MachineInput in{{93,now,true},{3,now,true},brew?Selection::Brew:Selection::None,brew,false};f.selection.consume(m,in,now);ShadowTransaction plan(now,pump.stats());m.tick(now,in,plan);assert(plan.commit(now,20000,pump));ctl+=5000;}const auto stats=pump.stats();const auto view=m.view();assert(stats.fault==ShadowFault::None);f.now=now;f.api.pollSelection();
        if(pending){assert(f.call(M::Get,"/api/v1/selection/"+std::to_string(ticket),{},readOnly)==200);if(f.result.find("pending")==std::string::npos){assert(f.result.find("busy")!=std::string::npos);pending=false;}}
        if(busy&&brew&&view.mode==MachineMode::Brew&&now>=nextWork){nextWork=now+100000;const auto gen=f.bank.generation(),rev=f.bank.find(1)->revision;const std::string base=std::to_string(gen)+"/1/"+std::to_string(rev);
            assert(f.call(M::Get,"/api/v1/catalog/"+std::to_string(gen)+"/0",{},readOnly)==200);assert(f.call(M::Get,"/api/v1/profiles/"+base,{},readOnly)==200);
            if(work%3==0){assert(f.call(M::Put,"/api/v1/profiles/"+base,edited)==200);assert(f.call(M::Put,"/api/v1/profiles/"+base,original)==409);}
            else if(work%3==1){assert(f.call(M::Put,"/api/v1/favorites/"+std::to_string(gen)+"/0/1")==200);}
            else{assert(f.call(M::Post,"/api/v1/profiles/"+std::to_string(gen),"{}")==400);assert(!pending);assert(f.call(M::Post,"/api/v1/select/"+base)==202);++ticket;pending=true;}
            if(now>=nextPreview){nextPreview=now+1000000;const auto before=f.bank.generation();const auto r=community.handle({M::Post,CommunityPreviewApi::Path,"application/json",document},full,now,f.out.data(),f.out.size());assert(r.status==200&&f.bank.generation()==before);++previews;}
            ++work;
        }
        trace.emplace_back(now,unsigned(view.mode),unsigned(view.fault),view.grant.demand.pump,view.grant.demand.heat,view.grant.demand.valve,view.grant.allowed,stats.logicalGate,view.grant.expires,stats.activations,stats.arms,stats.callbacks);
    };
    auto until=[&](MachineMode mode,uint64_t span){uint64_t end=now+span;while(m.view().mode!=mode&&now<end)step();assert(m.view().mode==mode);};
    until(MachineMode::Idle,100000);assert(f.call(M::Post,"/api/v1/select/1/1/1")==202);for(int i=0;i<20;++i){step();}assert(f.call(M::Get,"/api/v1/selection/1")==200&&f.result.find("applied")!=std::string::npos);
    brew=true;until(MachineMode::Brew,100000);const auto start=now;until(MachineMode::ShotComplete,31000000);assert(now-start>=30000000&&now-start<30100000);if(busy)assert(work>=290&&previews>=29);brew=false;until(MachineMode::Idle,100000);return trace;
}
static void isolation(){size_t compared=0;for(unsigned rate:{50u,60u,100u,120u}){const auto clean=workload(rate,false),loaded=workload(rate,true);assert(clean==loaded);compared+=clean.size();}std::cout<<compared<<" identical virtual machine/grant/pump observations across four 30-second baseline-versus-profile-service workload pairs including at least 116 maximum-size community previews; not physical scheduling evidence.\n";}

static void hmiTemperature(){
    constexpr PhaseLimits l{12,12,100,200,180000,85,98};ProfileLibrary bank(l);ProfileSelection selection;ProfileApi api(bank,selection,l,{20,1000000});ProfileName name{};assert(name.assign("Fixture",7));Program p{};p.count=1;p.phases[0].end=2;p.phases[0].stop.timeMs=1000;uint32_t id=0;assert(bank.create(0,name,p,id)==ProfileResult::Ok&&bank.setFavorite(1,0,id)==ProfileResult::Ok);
    HmiFavoriteQuery query;FavoriteIntent intent{};uint64_t now=1000000;assert(hmiTriggerRoute(1,7)==HmiTriggerRoute::Temperature&&hmiTriggerRoute(1,8)==HmiTriggerRoute::Unsupported&&hmiTriggerRoute(9,7)==HmiTriggerRoute::Unsupported);
    auto send=[&](const uint8_t*,size_t n){return n;};assert(query.trigger(now,2,7,now,HmiAction::ProfileTemperature));assert(query.send(++now,send));assert(!query.number(++now,1,intent));assert(query.sending()&&query.send(++now,send));assert(query.number(++now,95,intent)&&intent.action==HmiAction::ProfileTemperature&&intent.deciC==950);
    HmiSelectionBridge bridge;assert(bridge.submit(intent));bridge.poll(now,api,bank.generation());HmiSelectionStatus result{};assert(bridge.take(result)&&result.admission==ProfileResult::Ok&&bank.find(id)->program.temperatureC==95&&bank.find(id)->program.phases[0].end==2);
    uint16_t current=0;assert(LegacyHmiProfileAccess::readLocalFavoriteTemperature(api,bank.generation(),0,current)==ProfileResult::Ok&&current==950);
    FavoriteIntent read{bank.generation(),0,now,HmiAction::ReadTemperature};read.context=17;read.page=7;assert(bridge.submit(read));bridge.poll(now,api,bank.generation());assert(bridge.take(result)&&result.admission==ProfileResult::Ok&&result.context==17&&result.deciC==950);
    assert(LegacyHmiProfileAccess::editLocalFavoriteTemperature(api,2,0,930)==ProfileResult::Conflict);assert(LegacyHmiProfileAccess::editLocalFavoriteTemperature(api,bank.generation(),0,990)==ProfileResult::Invalid);
    query.reset();assert(query.trigger(now,bank.generation(),7,now,HmiAction::ProfileTemperature));assert(query.send(++now,send));assert(!query.number(++now,1,intent));query.pageChanged(0);assert(!query.send(++now,send));assert(!query.number(++now,95,intent));
    std::cout<<"Nextion profile temperature: two numeric reads, shared bank edit, stale generation, range and page-change rejection passed.\n";
}
static void hmiMain(){
    Fixture f;NativeRecipe r{};assert(r.name.assign("Main",4));r.program.count=1;auto& x=r.program.phases[0];x.start=2;x.end=3;x.restriction=9;x.curve=Curve::Linear;x.transitionMs=5000;x.stop.timeMs=30000;r.program.stop.weight=36;
    std::array<char,16384> body{};size_t n=0;assert(NativeProfileJson::encode(r,limits,body.data(),body.size(),n)==NativeJsonResult::Ok);
    assert(f.call(M::Post,"/api/v1/profiles/0",{body.data(),n})==201);assert(f.call(M::Put,"/api/v1/favorites/1/0/1")==200);
    uint64_t now=1000000;HmiFavoriteQuery q;HmiSelectionBridge bridge;FavoriteIntent intent{};HmiSelectionStatus reply{};
    assert(hmiTriggerRoute(1,3)==HmiTriggerRoute::EditMain&&hmiTriggerRoute(6,3)==HmiTriggerRoute::ReadMain);
    auto send=[](const uint8_t*,size_t count){return count;};
    assert(q.trigger(now,2,3,now,HmiAction::ReadMain)&&q.send(++now,send)&&q.number(++now,1,intent));
    assert(bridge.submit(intent));bridge.poll(now,f.api,2);assert(bridge.take(reply)&&reply.admission==ProfileResult::Ok&&reply.generation==2&&reply.slot==0);
    auto projection=reply.main;assert((projection.value==std::array<uint32_t,7>{1,1,20,30,5,3,90}));auto batch=hmiMainBatch(projection);assert(batch.size>0);
    std::string text(reinterpret_cast<const char*>(batch.bytes.data()),batch.size);assert(text.find("pf.pStart.val=20")!=std::string::npos&&text.find("pf.pLim.val=90")!=std::string::npos);
    projection.value[3]=35;projection.value[4]=7;
    assert(q.trigger(now,2,3,now,HmiAction::EditMain)&&q.send(++now,send)&&!q.number(++now,1,intent));
    for(size_t i=0;i<7;++i){std::string wire;while(q.sending()){assert(q.send(++now,[&](const uint8_t* p,size_t size){auto k=std::min<size_t>(3,size);wire.append(reinterpret_cast<const char*>(p),k);return k;}));}assert(wire==std::string("get ")+HmiMainNames[i]+std::string(3,char(255)));assert(q.number(++now,projection.value[i],intent)==(i==6));}
    assert(bridge.submit(intent));bridge.poll(now,f.api,2);assert(bridge.take(reply)&&reply.admission==ProfileResult::Ok);const auto* record=f.bank.find(1);assert(record&&record->revision==2&&record->program.phases[0].end==3.5f&&record->program.phases[0].transitionMs==7000&&record->program.phases[0].stop.timeMs==30000&&record->program.stop.weight==36);
    assert(f.call(M::Get,"/api/v1/profiles/3/1/2")==200);NativeRecipe fromWeb{};assert(NativeProfileJson::decode(f.result.data(),f.result.size(),limits,fromWeb)==NativeJsonResult::Ok&&fromWeb.program.phases[0].end==3.5f);
    assert(LegacyHmiProfileAccess::editLocalMain(f.api,2,0,projection)==ProfileResult::Conflict);auto bad=projection;bad.value[1]=0;assert(LegacyHmiProfileAccess::editLocalMain(f.api,3,0,bad)==ProfileResult::Invalid);bad=projection;bad.value[3]=999;assert(LegacyHmiProfileAccess::editLocalMain(f.api,3,0,bad)==ProfileResult::Invalid);assert(f.bank.generation()==3);
    Program incompatible=record->program;incompatible.phases[0].start=-1;assert(!projectHmiMain(incompatible,bad));incompatible=record->program;incompatible.count=2;assert(!projectHmiMain(incompatible,bad));incompatible=record->program;incompatible.adaptive.learning=0;assert(!projectHmiMain(incompatible,bad));
    assert(q.trigger(now,3,3,now,HmiAction::EditMain)&&q.send(++now,send)&&!q.number(++now,1,intent));q.pageChanged(7);assert(!q.send(++now,send)&&!q.number(++now,1,intent));
    std::cout<<"Nextion main profile: exact projection, eight fragmented reads, native roundtrip, web readback, revision/units/page rejection and untouched stop rules passed.\n";
}
static void hmiPhases(){
    // PI, soak, transition hold + ramp, main extraction, each with explicit roles.
    for(bool pressure:{false,true}){
        Fixture f;NativeRecipe r{};assert(r.name.assign("Legacy sequence",15));auto& p=r.program;p.count=5;p.stop.weight=36;
        auto& pi=p.phases[0];pi.meta.pressureMode=pressure;pi.end=pressure?3:2;pi.restriction=pressure?2:3;pi.stop.timeMs=5000;pi.stop.pressureAbove=3;pi.stop.water=12;pi.stop.weight=1;
        auto& sk=p.phases[1];sk.meta.soakEnabled=true;sk.meta.pressureMode=true;sk.end=2;sk.restriction=2.5f;sk.stop.timeMs=3000;sk.stop.pressureBelow=1;
        auto& hold=p.phases[2];hold.meta.preinfusionFinished=true;hold.meta.pressureMode=pressure;hold.end=3;hold.restriction=-1;hold.stop.timeMs=2000;
        auto& ramp=p.phases[3];ramp.meta.preinfusionFinished=true;ramp.meta.pressureMode=pressure;ramp.start=3;ramp.end=4;ramp.restriction=5;ramp.transitionMs=4000;ramp.stop.timeMs=4000;ramp.curve=Curve::Linear;
        auto& main=p.phases[4];main.meta.preinfusionFinished=true;main.meta.pressureMode=pressure;main.start=4;main.end=3;main.restriction=5;main.stop.timeMs=30000;main.transitionMs=5000;main.curve=Curve::Linear;
        assert(LegacyProgram::validate(p,limits));uint32_t id=0;assert(f.bank.create(0,r.name,p,id)==ProfileResult::Ok&&f.bank.setFavorite(1,0,id)==ProfileResult::Ok);
        HmiFavoriteQuery q;HmiSelectionBridge bridge;uint64_t now=1000000;auto send=[](const uint8_t*,size_t n){return n;};
        for(int page:{1,2,12}){
            const auto gen=f.bank.generation();FavoriteIntent intent{};HmiSelectionStatus receipt{};assert(hmiTriggerRoute(1,page)==HmiTriggerRoute::EditPhase);
            assert(q.trigger(now,gen,page,now,HmiAction::ReadPhase)&&q.send(++now,send)&&q.number(++now,1,intent));intent.context=42;
            assert(bridge.submit(intent));bridge.poll(now,f.api,gen);assert(bridge.take(receipt)&&receipt.admission==ProfileResult::Ok&&receipt.context==42&&receipt.page==page);
            auto values=receipt.phase;assert(hmiPhaseBatch(page,values).size>0);auto bad=values;bad.value[0]=0;assert(LegacyHmiProfileAccess::editLocalPhase(f.api,gen,0,page,bad)==ProfileResult::Invalid);
            if(page==1){values.value[2]=6;values.value[4]=35;}else if(page==2){values.value[1]=4;values.value[2]=25;}else {values.value[2]=35;values.value[6]=5;}
            assert(q.trigger(now,gen,page,now,HmiAction::EditPhase)&&q.send(++now,send)&&!q.number(++now,1,intent));
            for(size_t i=0;i<hmiPhaseFieldCount(page);++i){std::string wire;while(q.sending())assert(q.send(++now,[&](const uint8_t* b,size_t n){auto k=std::min<size_t>(n,2);wire.append(reinterpret_cast<const char*>(b),k);return k;}));assert(wire==std::string("get ")+hmiPhaseField(page,i)+std::string(3,char(255)));assert(q.number(++now,values.value[i],intent)==(i+1==hmiPhaseFieldCount(page)));}
            assert(bridge.submit(intent));bridge.poll(now,f.api,gen);assert(bridge.take(receipt)&&receipt.admission==ProfileResult::Ok);assert(LegacyHmiProfileAccess::editLocalPhase(f.api,gen,0,page,values)==ProfileResult::Conflict);
            HmiPhaseFields projected{};assert(LegacyHmiProfileAccess::readLocalPhase(f.api,gen+1,0,page,projected)==ProfileResult::Ok&&projected.value==values.value);
        }
        const auto gen=f.bank.generation();const auto* saved=f.bank.find(id);assert(saved->program.phases[0].stop.timeMs==6000&&saved->program.phases[0].stop.pressureAbove==3.5f&&saved->program.phases[1].end==2.5f&&saved->program.phases[2].end==3.5f&&saved->program.phases[3].stop.timeMs==5000&&saved->program.phases[4].stop.timeMs==30000&&saved->program.stop.weight==36);
        HmiMainFields m{};assert(LegacyHmiProfileAccess::readLocalMain(f.api,gen,0,m)==ProfileResult::Ok);m.value[3]=40;assert(LegacyHmiProfileAccess::editLocalMain(f.api,gen,0,m)==ProfileResult::Ok);
        assert(f.call(M::Get,"/api/v1/profiles/6/1/5")==200);NativeRecipe web{};assert(NativeProfileJson::decode(f.result.data(),f.result.size(),limits,web)==NativeJsonResult::Ok&&web.program.phases[4].end==4&&web.program.phases[2].end==3.5f&&web.program.stop.weight==36);
        HmiPhaseFields no{};auto unsafe=web.program;unsafe.phases[0].meta.preinfusionTarget=3;assert(!projectHmiPhase(unsafe,1,no));unsafe=web.program;unsafe.phases[3].stop.weight=1;assert(!projectHmiPhase(unsafe,12,no));unsafe=web.program;unsafe.phases[1].stop.pressureAbove=.123f;assert(!projectHmiPhase(unsafe,2,no));
        FavoriteIntent intent{};assert(q.trigger(now,6,12,now,HmiAction::EditPhase)&&q.send(++now,send)&&!q.number(++now,1,intent));q.pageChanged(3);assert(!q.send(++now,send)&&!q.number(++now,1,intent));
    }
    std::cout<<"Nextion PI, soak, transition and final extraction: pressure/flow roles, fragmented fields, exact roundtrip, preserved stops, shared web revision and invalid edit rejection passed.\n";
}
static void hmiContextRegression(){
    Fixture f;assert(f.call(M::Post,"/api/v1/profiles/0",recipe())==201);assert(f.call(M::Put,"/api/v1/favorites/1/0/1")==200);
    HmiSelectionBridge bridge;HmiSelectionStatus out{};const uint32_t gen=f.bank.generation();
    FavoriteIntent v{gen,0,100,HmiAction::ReadMain};v.page=3;v.context=42;
    assert(bridge.submit(v));bridge.poll(500101,f.api,gen);assert(bridge.take(out));
    assert(out.admission==ProfileResult::Conflict&&out.action==v.action&&out.generation==gen&&out.slot==0&&hmiCurrentContext(out,42,3));
    assert(!hmiCurrentContext(out,43,3)&&!hmiCurrentContext(out,42,7));
    v.created=600000;v.action=static_cast<HmiAction>(255);assert(bridge.submit(v));bridge.poll(v.created,f.api,gen);assert(bridge.take(out)&&out.admission==ProfileResult::Invalid&&!out.receipt.ticket);
    v.action=HmiAction::SelectFavorite;v.page=0;v.context=44;assert(bridge.submit(v));bridge.poll(v.created,f.api,gen);assert(bridge.pending());
    MachineSettings settings{{1,170,-.2f,12,150000,30000,20000,20000,180000000},{60,.27f,-.2f,12},50000,120000,limits,{93,140,11,2,3,100,2,4,true,true,200000},{3000000,8000000,1000000,85,4},50000};MachineShadow machine(settings);
    assert(f.selection.consume(machine,{}));bridge.poll(v.created+1,f.api,gen);assert(bridge.take(out)&&out.receipt.ticket&&hmiCurrentContext(out,44,0));assert(!hmiCurrentContext(out,45,0));
    HmiFavoriteQuery q;FavoriteIntent intent{};auto send=[](const uint8_t*,size_t n){return n;};uint64_t now=700000;
    assert(q.trigger(now,gen,7,now,HmiAction::ProfileTemperature));q.generationChanged(gen);assert(q.send(++now,send));assert(!q.number(++now,1,intent));q.generationChanged(gen);assert(q.send(++now,send));assert(q.number(++now,95,intent)&&intent.page==7&&intent.deciC==950);
    assert(q.trigger(now,gen,3,now,HmiAction::ReadMain));assert(q.send(++now,send));q.generationChanged(gen+1);assert(!q.number(++now,1,intent));assert(!q.trigger(now,gen+1,3,now));
    std::cout<<"HMI context regression: expired reads, unknown action rejection, delayed selection context, temperature page and catalog-generation invalidation passed.\n";
}
static void hmiSaveStatus(){
    Fixture f;assert(f.call(M::Post,"/api/v1/profiles/0",recipe())==201);
    assert(f.call(M::Put,"/api/v1/favorites/1/0/1")==200);
    HmiSelectionBridge bridge;HmiSelectionStatus out{};const auto gen=f.bank.generation();
    FavoriteIntent v{gen,0,100,HmiAction::SaveStatus};v.page=0;v.context=91;
    const char* expected[]={"Save unavailable","No verified save","Last verified save matches","Unsaved","Storage uncertain"};
    for(unsigned i=0;i<5;++i){
        assert(hmiTriggerRoute(8,0)==HmiTriggerRoute::SaveStatus&&!hmiQueryPage(HmiAction::SaveStatus,0));
        assert(bridge.submit(v));bridge.poll(101,f.api,gen,{DurabilityState(i),DurabilityState::Matches});
        assert(bridge.take(out)&&out.admission==ProfileResult::Ok&&out.storage==DurabilityState(i)&&hmiCurrentContext(out,91,0));
        auto b=hmiSelectionNotice(out);std::string wire(reinterpret_cast<const char*>(b.bytes.data()),b.size);
        assert(wire.find(expected[i])!=std::string::npos&&wire.find("Profile selected")==std::string::npos);
        assert(f.bank.generation()==gen&&f.bank.find(1)->revision==1&&!out.receipt.ticket);
    }
    v.page=-1;assert(bridge.submit(v));bridge.poll(101,f.api,gen);assert(bridge.take(out)&&out.admission==ProfileResult::Invalid);
    v.page=0;v.generation=gen-1;assert(bridge.submit(v));bridge.poll(101,f.api,gen);assert(bridge.take(out)&&out.admission==ProfileResult::Conflict);
    v.generation=gen;v.action=HmiAction::EditMain;assert(bridge.submit(v));bridge.poll(101,f.api,gen);assert(bridge.take(out)&&out.admission==ProfileResult::Invalid);
    assert(f.bank.generation()==gen&&f.bank.find(1)->revision==1);
    std::cout<<"5 read-only HMI save states, stale/invalid page rejection and no catalog mutation passed.\n";
}
int main(){hmiSaveStatus();hmiContextRegression();hmiTemperature();hmiMain();hmiPhases();apiTests();budgets();selection();hmiIntegration();integrated();isolation();}
