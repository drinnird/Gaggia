#include "TelemetryJson.h"
#include "ProfileSelection.h"
#include "ShadowTransaction.h"
#include <cassert>
#include <cstring>
#include <iostream>
#include <limits>
#include <random>
#include <string>
using namespace gaggia::target;
static Program recipe(){Program p{};p.count=2;p.phases[0].meta.pressureMode=true;p.phases[0].meta.preinfusionFinished=true;p.phases[0].start=2;p.phases[0].end=9;p.phases[0].curve=Curve::Linear;p.phases[0].transitionMs=500;p.phases[0].stop.timeMs=1000;p.phases[1].end=2;p.phases[1].restriction=9;p.phases[1].stop.timeMs=1000;p.adaptive={0,3,100,500,.8f,3.5f,.5f,1.f};return p;}
static void integrated(){
    using namespace gaggia::simulation;
    constexpr PhaseLimits limits{12,12,100,200,180000};unsigned releases=0;
    for(unsigned rate:{50u,60u,100u,120u}){
        MachineSettings cfg{{1,170,-.2f,12,150000,30000,20000,20000,180000000},{rate==50||rate==100?50u:60u,.27f,-.2f,12},50000,120000,limits,{93,140,11,2,3,100,2,4,true,true,200000},{3000000,8000000,1000000,85,4},50000};
        MachineShadow a(cfg),b(cfg);assert(a.selectManual(2,0)&&b.selectManual(2,0));
        ProfileLibrary bank(limits);ProfileSelection selection;ProfileName name{};assert(name.assign("Adaptive",8));uint32_t id=0,ticket=0;auto p=recipe();assert(bank.create(0,name,p,id)==ProfileResult::Ok);auto conventional=p;conventional.adaptive={};
        ShadowPump pa,pb;LineTiming timing{};assert(timingFor(rate,timing)&&pa.reset(0)&&pb.reset(0));uint64_t now=0;for(int i=0;i<33;++i){now+=timing.nominalUs;pa.edge(now,[](uint64_t){return true;});pb.edge(now,[](uint64_t){return true;});}
        uint64_t edge=now+timing.nominalUs,alarm=UINT64_MAX,ctl=now;bool brew=false;TelemetryCapture capture;ShotTrace<16> trace;LiveTelemetry latest{};unsigned phaseMask=0,estimates=0;
        auto step=[&](){now=std::min({edge,alarm,ctl});if(now==alarm){pa.expired(now);pb.expired(now);alarm=UINT64_MAX;}if(now==edge){pa.edge(now,[](uint64_t){return true;});pb.edge(now,[](uint64_t){return true;});assert(pa.stats().pending==pb.stats().pending);if(pa.stats().pending)alarm=now+timing.gateUs;edge+=timing.nominalUs;}
            if(now==ctl){MachineInput in{{93,now,true},{3,now,true},brew?Selection::Brew:Selection::None,brew,false};selection.consume(a,in);ShadowTransaction x(now,pa.stats()),y(now,pb.stats());a.tick(now,in,x);b.tick(now,in,y);assert(x.commit(now,20000,pa)&&y.commit(now,20000,pb));const auto av=a.view(),bv=b.view();assert(av.mode==bv.mode&&av.grant.allowed==bv.grant.allowed&&av.grant.demand.pump==bv.grant.demand.pump&&av.grant.demand.heat==bv.grant.demand.heat&&av.grant.demand.valve==bv.grant.demand.valve&&av.grant.expires==bv.grant.expires&&a.phase()==b.phase());const auto identity=selection.selected();latest=capture.captureMachine(now,a,in,true,identity.id,identity.revision);trace.consume(now,latest);if(latest.shotRunning){assert(latest.source.recipeId==id&&latest.source.recipeRevision==1&&latest.source.adaptive&&latest.source.phaseKnown&&latest.source.phaseElapsedMs==a.phaseElapsedMs());phaseMask|=1u<<latest.phase;if(latest.source.flowStampUs){assert(latest.source.flowStampUs==a.flowStamp()&&latest.source.flowStampUs<=now);++estimates;}}++releases;ctl+=5000;}
            assert(pa.stats().fault==ShadowFault::None&&pb.stats().fault==ShadowFault::None&&pa.stats().activations==pb.stats().activations);};
        auto until=[&](MachineMode mode,uint64_t span){uint64_t end=now+span;while(a.view().mode!=mode&&now<end)step();assert(a.view().mode==mode);};
        until(MachineMode::Idle,100000);assert(selection.submit(bank,bank.generation(),id,1,ticket)==ProfileResult::Ok&&b.load(conventional));step();while(a.manualSelected())step();SelectionReceipt r{};assert(selection.take(r)&&r.result==SelectionResult::Applied);brew=true;until(MachineMode::Brew,100000);
        assert(bank.replace(bank.generation(),id,1,name,p)==ProfileResult::Ok);assert(selection.submit(bank,bank.generation(),id,2,ticket)==ProfileResult::Ok);while(!selection.take(r))step();assert(r.result==SelectionResult::Busy&&selection.selected().revision==1);
        until(MachineMode::ShotComplete,3000000);assert(phaseMask==3&&estimates&&latest.source.recipeRevision==1&&!latest.source.flowStampUs&&!latest.source.phaseKnown&&trace.summary().recipeRevision==1);brew=false;until(MachineMode::Idle,100000);
    }
    std::cout<<releases<<" paired adaptive-fallback versus conventional machine releases across all four rates, with actual post-commit capture and catalog revision change, identical logical grants, phase and activation counts.\n";
}
int main(){integrated();}
