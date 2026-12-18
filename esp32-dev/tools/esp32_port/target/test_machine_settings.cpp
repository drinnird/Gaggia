#include "WebHeaders.h"
#include "ShadowTransaction.h"
#include <cassert>
#include <iostream>
#include <string>
#include <thread>
using namespace gaggia::target;
using namespace gaggia::simulation;
constexpr PhaseLimits limits{12,12,100,200,180000,85,98};
static MachineSettings config(unsigned rate=60){return {{1,170,-.2f,12,150000,30000,20000,20000,180000000},{rate==50||rate==100?50u:60u,.27f,-.2f,12},50000,120000,limits,{93,140,11,2,3,100,2,4,true,true,900000000},{3000000,8000000,1000000,85,4},50000};}
static void controller(){
    unsigned rejected=0,observations=0;
    for(unsigned rate:{50u,60u,100u,120u}){
        MachineShadow a(config(rate)),b(config(rate));Program program{};program.count=1;program.phases[0].end=2;program.phases[0].stop.timeMs=30000;assert(a.load(program)&&b.load(program));BrewSettingsMailbox channel;ShadowPump pa,pb;LineTiming timing{};assert(timingFor(rate,timing)&&pa.reset(0)&&pb.reset(0));uint64_t now=0;
        for(unsigned i=0;i<33;++i){now+=timing.nominalUs;pa.edge(now,[](uint64_t){return true;});pb.edge(now,[](uint64_t){return true;});}
        uint64_t edge=now+timing.nominalUs,alarm=UINT64_MAX,ctl=now;bool brew=false;uint32_t ticket=0;BrewSettingsReceipt receipt{};
        auto step=[&](){now=std::min({edge,alarm,ctl});if(now==alarm){pa.expired(now);pb.expired(now);alarm=UINT64_MAX;}if(now==edge){pa.edge(now,[](uint64_t){return true;});pb.edge(now,[](uint64_t){return true;});if(pa.stats().pending)alarm=now+timing.gateUs;edge+=timing.nominalUs;}if(now==ctl){MachineInput input{{92,now,true},{3,now,true},brew?Selection::Brew:Selection::None,brew,false};if(brew&&channel.snapshot().revision&&channel.submit(channel.snapshot().revision,950,ticket)){}channel.consume(b,input);if(channel.take(receipt)){assert(receipt.outcome==SettingsOutcome::Busy);++rejected;}
            ShadowTransaction ta(now,pa.stats()),tb(now,pb.stats());a.tick(now,input,ta);b.tick(now,input,tb);assert(ta.commit(now,20000,pa)&&tb.commit(now,20000,pb));ctl+=5000;}
            assert(pa.stats().fault==ShadowFault::None&&pb.stats().fault==ShadowFault::None);};
        while(a.view().mode!=MachineMode::Idle){step();}assert(channel.snapshot().revision==1&&channel.snapshot().deciC==930);brew=true;const uint64_t end=now+31000000;
        while(now<end){step();const auto x=a.view(),y=b.view();assert(x.mode==y.mode&&x.fault==y.fault&&x.grant.allowed==y.grant.allowed&&x.grant.demand.pump==y.grant.demand.pump&&x.grant.demand.heat==y.grant.demand.heat&&x.grant.demand.valve==y.grant.demand.valve&&x.grant.expires==y.grant.expires&&pa.stats().logicalGate==pb.stats().logicalGate&&pa.stats().activations==pb.stats().activations);++observations;}
        assert(a.view().mode==MachineMode::ShotComplete&&b.defaultBrewTemperature()==93);brew=false;while(b.view().mode!=MachineMode::Idle){step();}assert(channel.submit(1,945,ticket));channel.consume(b,{});assert(channel.take(receipt)&&receipt.outcome==SettingsOutcome::Applied&&receipt.snapshot.revision==2&&b.idleTemperature()==94.5f);assert(!channel.submit(1,950,ticket));
        assert(channel.submit(2,945,ticket));channel.consume(b,{});assert(channel.take(receipt)&&receipt.outcome==SettingsOutcome::Applied&&receipt.snapshot.revision==2);
        assert(channel.submit(2,990,ticket));channel.consume(b,{});assert(channel.take(receipt)&&receipt.outcome==SettingsOutcome::Invalid&&b.defaultBrewTemperature()==94.5f);
        program.temperatureC=91;assert(b.load(program)&&b.idleTemperature()==91&&b.defaultBrewTemperature()==94.5f);assert(b.selectManual(2,0)&&b.idleTemperature()==94.5f);
    }
    std::cout<<observations<<" identical machine observations over four 31 s trace pairs, "<<rejected<<" rejected settings attempts, idle apply/no-op/conflict/invalid, manual inheritance and profile precedence passed.\n";
}
static void api(){
    MachineShadow m(config());BrewSettingsMailbox mb;MachineSettingsApi api(mb);char out[256];constexpr VerifiedAccess full{true,true,true,true,true};
    auto call=[&](ApiMethod method,std::string_view path,std::string_view body={},VerifiedAccess access={true,true,true,true,true},size_t cap=sizeof out){return api.handle({method,path,"application/json",body},access,1,out,cap).status;};
    assert(call(ApiMethod::Get,"/api/v1/settings")==503);mb.consume(m,{});assert(call(ApiMethod::Get,"/api/v1/settings")==200&&std::string(out)=="{\"revision\":1,\"brew_temperature_deci_c\":930}");
    for(unsigned mask=0;mask<31;++mask){VerifiedAccess v{bool(mask&1),bool(mask&2),bool(mask&4),bool(mask&8),bool(mask&16)};assert(call(ApiMethod::Put,"/api/v1/settings/1","950",v)==(mask&1?403:401));}
    for(auto body:{"","0","849","981","-1","950.0","9e2","0950","950 ","4294967296","{}"})assert(call(ApiMethod::Put,"/api/v1/settings/1",body)==400);
    for(auto route:{"/api/v1/settings/0","/api/v1/settings/01","/api/v1/settings/1/","/api/v1/settings/4294967296","/api/v1/settings/receipt/0"})assert(call(ApiMethod::Put,route,"950")==404);
    assert(call(ApiMethod::Put,"/api/v1/settings/1","950",full,255)==507);
    for(unsigned i=1;i<=1000;++i){const auto receipt="/api/v1/settings/receipt/"+std::to_string(i);assert(call(ApiMethod::Put,"/api/v1/settings/1","950")==202);assert(call(ApiMethod::Put,"/api/v1/settings/1","950")==409);assert(call(ApiMethod::Get,receipt)==200&&std::string(out).find("pending")!=std::string::npos);mb.consume(m,{});api.poll();assert(call(ApiMethod::Get,receipt)==200&&std::string(out).find("busy")!=std::string::npos);assert(m.defaultBrewTemperature()==93);}
    std::cout<<"31 authorization masks, malformed body/routes, short buffer and 1000 startup-busy receipt cycles passed.\n";
}
int main(){controller();api();}
