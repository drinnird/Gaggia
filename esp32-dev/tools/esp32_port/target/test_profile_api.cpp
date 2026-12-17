#include "ProfileApi.h"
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
        auto step=[&](){now=std::min({edge,alarm,ctl});if(now==alarm){pump.expired(now);alarm=UINT64_MAX;}if(now==edge){pump.edge(now,[](uint64_t){return true;});if(pump.stats().pending)alarm=now+t.gateUs;edge+=t.nominalUs;}if(now==ctl){MachineInput in{{93,now,true},{3,now,true},brew?Selection::Brew:Selection::None,brew,false};f.selection.consume(m,in);ShadowTransaction plan(now,pump.stats());m.tick(now,in,plan);assert(plan.commit(now,20000,pump));ctl+=5000;}assert(pump.stats().fault==ShadowFault::None);f.now=now;f.api.pollSelection();};
        auto until=[&](MachineMode mode,uint64_t span){uint64_t end=now+span;while(m.view().mode!=mode&&now<end)step();assert(m.view().mode==mode);};
        until(MachineMode::Idle,100000);assert(f.call(M::Post,"/api/v1/select/1/1/1")==202);for(int i=0;i<20;++i)step();assert(f.call(M::Get,"/api/v1/selection/1")==200&&f.result.find("applied")!=std::string::npos);
        brew=true;until(MachineMode::Brew,100000);auto start=now;
        v.program.phases[0].stop.timeMs=1500;assert(NativeProfileJson::encode(v,limits,text.data(),text.size(),n)==NativeJsonResult::Ok);assert(f.call(M::Put,"/api/v1/profiles/1/1/1",{text.data(),n})==200);
        assert(f.call(M::Post,"/api/v1/select/2/1/2")==202);for(int i=0;i<20;++i)step();assert(f.call(M::Get,"/api/v1/selection/2")==200&&f.result.find("busy")!=std::string::npos);
        until(MachineMode::ShotComplete,2000000);assert(now-start>=500000&&now-start<550000);
        brew=false;until(MachineMode::Idle,100000);assert(f.call(M::Post,"/api/v1/select/2/1/2")==202);for(int i=0;i<20;++i)step();assert(f.call(M::Get,"/api/v1/selection/3")==200&&f.result.find("applied")!=std::string::npos);
        brew=true;until(MachineMode::Brew,100000);start=now;until(MachineMode::ShotComplete,2000000);assert(now-start>=1500000&&now-start<1550000);
    }
    std::cout<<"4 end-to-end API selection and active-shot edit-isolation extraction pairs passed across all four zero-cross rates.\n";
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
    auto step=[&](){now=std::min({edge,alarm,ctl});if(now==alarm){pump.expired(now);alarm=UINT64_MAX;}if(now==edge){pump.edge(now,[](uint64_t){return true;});if(pump.stats().pending)alarm=now+t.gateUs;edge+=t.nominalUs;}if(now==ctl){MachineInput in{{93,now,true},{3,now,true},brew?Selection::Brew:Selection::None,brew,false};f.selection.consume(m,in);ShadowTransaction plan(now,pump.stats());m.tick(now,in,plan);assert(plan.commit(now,20000,pump));ctl+=5000;}const auto stats=pump.stats();const auto view=m.view();assert(stats.fault==ShadowFault::None);f.now=now;f.api.pollSelection();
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
    until(MachineMode::Idle,100000);assert(f.call(M::Post,"/api/v1/select/1/1/1")==202);for(int i=0;i<20;++i)step();assert(f.call(M::Get,"/api/v1/selection/1")==200&&f.result.find("applied")!=std::string::npos);
    brew=true;until(MachineMode::Brew,100000);const auto start=now;until(MachineMode::ShotComplete,31000000);assert(now-start>=30000000&&now-start<30100000);if(busy)assert(work>=290&&previews>=29);brew=false;until(MachineMode::Idle,100000);return trace;
}
static void isolation(){size_t compared=0;for(unsigned rate:{50u,60u,100u,120u}){const auto clean=workload(rate,false),loaded=workload(rate,true);assert(clean==loaded);compared+=clean.size();}std::cout<<compared<<" identical virtual machine/grant/pump observations across four 30-second baseline-versus-profile-service workload pairs including at least 116 maximum-size community previews; not physical scheduling evidence.\n";}

int main(){apiTests();budgets();selection();integrated();isolation();}
