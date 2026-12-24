#include "LegacyProgram.h"
#include "ShadowTransaction.h"
#include <cassert>
#include <iostream>
#include <algorithm>
using namespace gaggia::target;using namespace gaggia::control;using namespace gaggia::simulation;
constexpr Policy policy{1,150,-.2f,12,100000,30000,15000,15000,60000000};
SessionInput input(uint64_t now,bool brew){return {{93,now,true},{3,now,true},brew?Selection::Brew:Selection::None,!brew,false,false,false};}
static void adaptiveExecution(){
    unsigned captures=0;for(unsigned rate:{50u,60u,100u,120u}){
        LineTiming t{};assert(timingFor(rate,t));ShadowPump shadow;assert(shadow.reset(0));uint64_t now=0;
        auto arm=[](uint64_t){return true;};for(int i=0;i<33;++i){now+=t.nominalUs;shadow.edge(now,arm);}
        ProfileBrew brew(policy,{rate/t.divider,.27f,-.2f,12},50000,100000,{12,12,100,200,60000});
        Program recipe{};recipe.count=2;recipe.phases[0].meta.pressureMode=true;recipe.phases[0].meta.preinfusionFinished=true;recipe.phases[0].end=3;recipe.phases[0].stop.timeMs=1000;
        recipe.phases[1].end=2;recipe.phases[1].restriction=9;recipe.phases[1].stop.timeMs=3000;recipe.adaptive={0,3,100,500,1,4,.5,1};assert(brew.load(recipe));
        uint64_t edge=now+t.nominalUs,alarm=UINT64_MAX,ctl=now;bool held=false,qualify=true;
        auto step=[&](){now=std::min({edge,alarm,ctl});if(now==alarm){shadow.expired(now);alarm=UINT64_MAX;}if(now==edge){shadow.edge(now,arm);if(shadow.stats().pending)alarm=now+t.gateUs;edge+=t.nominalUs;}if(now==ctl){ShadowTransaction plan(now,shadow.stats());ShadowAdaptiveInput q{1,now,1,1,1,3,true};brew.tick(now,input(now,held),plan,false,qualify&&brew.phase()==1?&q:nullptr);assert(plan.commit(now,brew.maxPlanningUs(),shadow));ctl+=5000;}assert(shadow.stats().fault==ShadowFault::None);};
        step();held=true;while(brew.state()!=SessionState::Running)step();auto start=now;while(brew.phase()!=1&&now-start<1500000)step();assert(brew.phase()==1);
        while(brew.phaseElapsedMs()<1000&&now-start<2500000){step();}assert(brew.shadowTarget()>2.9f&&brew.shadowTarget()<=3&&brew.shadowRestriction()==9);qualify=false;while(brew.phaseElapsedMs()<1100&&now-start<2700000){step();}assert(brew.shadowTarget()==2&&brew.shadowRestriction()==9);qualify=true;while(brew.phaseElapsedMs()<1200&&now-start<2800000){step();}assert(brew.shadowTarget()==2);++captures;
        while(brew.state()==SessionState::Running&&now-start<4500000){step();}assert(brew.state()!=SessionState::Running&&brew.state()!=SessionState::Faulted);
    }std::cout<<captures<<" adaptive shadow extractions through real ProfileBrew tick, pump transaction, slew, fallback and normal stop passed.\n";
}
int main(){adaptiveExecution();unsigned shots=0,transitions=0;uint64_t cycles=0;
    for(unsigned rate:{50u,60u,100u,120u}){
        LineTiming t{};assert(timingFor(rate,t));ShadowPump shadow;assert(shadow.reset(0));uint64_t now=0;
        auto arm=[](uint64_t){return true;};for(int i=0;i<33;++i){now+=t.nominalUs;shadow.edge(now,arm);}
        ProfileBrew brew(policy,{rate/t.divider,.27f,-.2f,12},50000,100000,{12,12,100,200,60000});
        Program recipe{};recipe.count=4;recipe.phases[0].end=2;recipe.phases[0].stop.timeMs=1000;recipe.phases[1].meta.pressureMode=true;recipe.phases[1].end=-1;recipe.phases[1].stop.timeMs=500;
        recipe.phases[2].meta.pressureMode=true;recipe.phases[2].start=3;recipe.phases[2].end=6;recipe.phases[2].curve=Curve::Linear;recipe.phases[2].transitionMs=1000;recipe.phases[2].stop.timeMs=1500;
        recipe.phases[3].end=2;recipe.phases[3].stop.timeMs=1000;assert(brew.load(recipe));
        uint64_t edge=now+t.nominalUs,alarm=UINT64_MAX,control=now;bool held=false;
        auto step=[&](){now=std::min({edge,alarm,control});if(now==alarm){shadow.expired(now);alarm=UINT64_MAX;}if(now==edge){shadow.edge(now,arm);if(shadow.stats().pending)alarm=now+t.gateUs;edge+=t.nominalUs;}if(now==control){ShadowTransaction plan(now,shadow.stats());brew.tick(now,input(now,held),plan);assert(plan.commit(now,brew.maxPlanningUs(),shadow));control+=5000;++cycles;}assert(shadow.stats().fault==ShadowFault::None);};
        step();assert(brew.state()==SessionState::Ready);
        for(unsigned shot=0;shot<3;++shot){held=true;while(brew.state()!=SessionState::Running)step();assert(!brew.load(recipe));assert(brew.estimate().clicks==0);auto start=now;size_t phase=0;uint64_t soakClicks=0;
            while(brew.state()==SessionState::Running&&now-start<5000000){step();if(brew.state()==SessionState::Running&&brew.phase()!=phase){assert(brew.phase()==phase+1);phase=brew.phase();++transitions;if(phase==1)soakClicks=shadow.stats().activations;if(phase==2)assert(shadow.stats().activations==soakClicks);}
                if(brew.state()==SessionState::Running&&brew.phase()==1)assert(brew.demand(now).pump==0);}
            assert(phase==3&&brew.state()!=SessionState::Running&&now-start>=4000000&&now-start<4020000&&brew.estimate().clicks>0);
            auto clicks=shadow.stats().activations;while(now-start<5000000)step();assert(brew.state()==SessionState::WaitRelease&&shadow.stats().activations==clicks);held=false;while(brew.state()!=SessionState::Ready)step();++shots;
        }
        // Invalid profile cannot replace the last valid one. Global time stop
        // executes through the actual session/transaction path.
        Program bad=recipe;bad.count=0;assert(!brew.load(bad));recipe.stop.timeMs=1200;assert(brew.load(recipe));held=true;while(brew.state()!=SessionState::Running)step();auto start=now;while(brew.state()==SessionState::Running&&now-start<2000000)step();assert(now-start>=1200000&&now-start<1220000&&brew.state()!=SessionState::Faulted);
    }
    std::cout<<"PASS: "<<shots<<" multi-phase shadow extractions, "<<transitions<<" phase transitions, "<<cycles<<" control releases, legacy no-maintenance soak sentinel, held-switch inhibition and four global time stops\n";
}
