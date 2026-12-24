#include "BrewControl.h"
#include "ShadowTransaction.h"
#include <cassert>
#include <iostream>
#include <algorithm>
using namespace gaggia::target;using namespace gaggia::control;using namespace gaggia::simulation;
constexpr Policy policy{1,150,-.2f,12,100000,30000,15000,15000,60000000};
SessionInput input(uint64_t now,bool brew){return {{93,now,true},{3,now,true},brew?Selection::Brew:Selection::None,!brew,false,false,false};}
int main(){
    unsigned shots=0;uint64_t ticks=0;
    for(unsigned rate:{50u,60u,100u,120u}){
        LineTiming t{};assert(timingFor(rate,t));unsigned hz=rate/t.divider;
        ShadowPump shadow;assert(shadow.reset(0));uint64_t now=0;
        auto arm=[](uint64_t){return true;};for(int i=0;i<33;++i){now+=t.nominalUs;shadow.edge(now,arm);}
        BrewControl brew(policy,{hz,.27f,-.2f,12.f},50000,100000);BrewCommand cmd{{false,true,false,false,0,0,0},2,0,4};
        uint64_t edge=now+t.nominalUs,alarm=UINT64_MAX,control=now;bool held=false;
        auto step=[&](){now=std::min({edge,alarm,control});if(now==alarm){shadow.expired(now);alarm=UINT64_MAX;}if(now==edge){shadow.edge(now,arm);if(shadow.stats().pending)alarm=now+t.gateUs;edge+=t.nominalUs;}if(now==control){ShadowTransaction plan(now,shadow.stats());brew.tick(now,input(now,held),cmd,plan);assert(plan.commit(now,brew.maxPlanningUs(),shadow));control+=5000;++ticks;}assert(shadow.stats().fault==ShadowFault::None);};
        step();assert(brew.state()==SessionState::Ready);
        for(unsigned shot=0;shot<3;++shot){held=true;while(brew.state()!=SessionState::Running)step();assert(brew.estimate().clicks==0&&brew.estimate().weight==0);
            const auto start=now;while(brew.state()==SessionState::Running&&now-start<20000000)step();assert(brew.state()==SessionState::Drain||brew.state()==SessionState::WaitRelease);assert(brew.estimate().weight>=4);const auto clicks=shadow.stats().activations;
            while(now-start<22000000){step();}assert(brew.state()==SessionState::WaitRelease&&shadow.stats().activations==clicks);held=false;while(brew.state()!=SessionState::Ready)step();++shots;
        }
        held=true;while(brew.state()!=SessionState::Running)step();cmd.stopWeight=5;while(brew.state()==SessionState::Running)step();assert(brew.state()==SessionState::Faulted&&brew.demand(now).pump==0);
    }
    // Direct estimator boundaries and deterministic reset after unrelated history.
    PumpRegulation pump({60,.27f,-.2f,12});ShotEstimator e(100000,30000);PredictivePhase p{};
    assert(e.begin({1000,50,true,60},{3,1000,true},pump));e.forceStart();assert(e.pressure({3,51000,true},pump)==false); // stale pressure interval
    assert(e.begin({100000,100,true,60},{3,100000,true},pump));assert(e.pressure({3,125000,true},pump));assert(e.pressure({3,150000,true},pump));assert(e.flow({150000,103,true,60},pump,p));auto first=e.estimate();assert(first.weight>0&&first.clicks==3);
    assert(e.begin({200000,200,true,60},{3,200000,true},pump));assert(e.pressure({3,225000,true},pump));assert(e.pressure({3,250000,true},pump));assert(e.flow({250000,203,true,60},pump,p));auto second=e.estimate();assert(first.weight==second.weight&&first.water==second.water&&first.flow==second.flow&&second.clicks==3);
    assert(!e.flow({300000,204,true,50},pump,p)&&!e.estimate().valid);
    assert(!e.begin({400000,0,true,50},{3,400000,true},pump));
    assert(e.begin({400000,0,true,60},{3,400000,true},pump));
    assert(e.pressure({3,400000,true},pump));assert(!e.pressure({4,400000,true},pump));
    // Each fault is injected into the integrated controller, not only a leaf.
    for(unsigned scenario=0;scenario<7;++scenario){
        ShadowPump sh;assert(sh.reset(0));for(unsigned i=1;i<=33;++i)sh.edge(i*16667ULL,[](uint64_t){return true;});
        const auto now=33*16667ULL;BrewControl b(policy,{60,.27f,-.2f,12},50000,100000);BrewCommand c{{false,true,false,false,0,0,0},2,0,0};
        b.tick(now,input(now,false),c,sh);assert(b.state()==SessionState::Ready);
        b.tick(now+1000,input(now+1000,true),c,sh);assert(b.state()==SessionState::Running);
        auto fault=input(now+6000,true);auto time=now+6000;
        switch(scenario){case 0:fault.pressure.valid=false;break;case 1:fault.temperature.valid=false;break;case 2:c.target=NAN;break;case 3:fault.stop=true;break;case 4:fault.selection=Selection::Steam;break;case 5:time=now+120000;fault=input(time,true);break;case 6:fault.pressure.time=time+1;break;}
        b.tick(time,fault,c,sh);assert(b.state()==(scenario==4?SessionState::Drain:SessionState::Faulted)&&b.demand(time).pump==0&&!b.estimate().valid);
    }
    std::cout<<"PASS: "<<shots<<" consecutive shadow extractions, "<<ticks<<" control releases, held-switch inhibition, immutable stop target, estimator reset and invalidation, 6 integrated fault injections and normal mode exit\n";
}
