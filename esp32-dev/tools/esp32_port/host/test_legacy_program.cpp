#include "../target/LegacyProgram.h"
#include "profiling_phases.h"
#include <cassert>
#include <random>
#include <iostream>
using namespace gaggia::target;
constexpr PhaseLimits limits{12,12,100,200,60000};
int main(){
    std::mt19937 rng(20261216);unsigned comparisons=0;
    for(unsigned trial=0;trial<200;++trial){
        Program p{};Profile legacy;p.count=6;
        for(size_t k=0;k<p.count;++k){auto& x=p.phases[k];x.meta.pressureMode=(rng()%2)!=0;x.start=float(rng()%9);x.end=float(rng()%9+1);x.restriction=float(rng()%8+1);x.transitionMs=rng()%1500;x.curve=static_cast<Curve>(rng()%5);x.stop.timeMs=k+1==p.count?-1:int32_t(rng()%1000);
            Phase a{};a.type=x.meta.pressureMode?PHASE_TYPE::PHASE_TYPE_PRESSURE:PHASE_TYPE::PHASE_TYPE_FLOW;a.target=Transition(x.start,x.end,static_cast<TransitionCurve>(x.curve),x.transitionMs);a.restriction=x.restriction;a.stopConditions.time=x.stop.timeMs;legacy.addPhase(a);}
        PhaseProfiler old(legacy);LegacyProgram engine(limits);assert(engine.load(p)&&engine.begin(123456));
        for(uint32_t t=0;t<6000;t+=37){SensorState s{};s.smoothedPressure=float(rng()%100)/10;s.smoothedPumpFlow=float(rng()%80)/10;
            old.updatePhase(t,s);assert(!old.isFinished());auto& ph=old.getCurrentPhase();BrewCommand c;
            assert(engine.step(123456+1000ULL*t,{s.smoothedPressure,s.smoothedPumpFlow,0,0},c)==ProgramState::Running);
            assert(engine.index()==size_t(ph.getIndex())&&c.target==ph.getTarget()&&c.restriction==ph.getRestriction()&&c.phase.pressureMode==(ph.getType()==PHASE_TYPE::PHASE_TYPE_PRESSURE));++comparisons;
        }
    }
    // Test each legacy threshold independently at both sides and equality.
    unsigned threshold=0;
    for(unsigned which=0;which<7;++which)for(int offset=-1;offset<=1;++offset){
        Program p{};p.count=2;p.phases[0].end=2;p.phases[1].end=3;auto& x=p.phases[0].stop;PhaseStopConditions old{};SensorState s{};uint32_t t=0;
        const float v=2.f+float(offset)*.25f;
        switch(which){case 0:x.timeMs=2000;old.time=2000;t=uint32_t(2000+offset);break;case 1:x.pressureAbove=2;old.pressureAbove=2;s.smoothedPressure=v;break;case 2:x.pressureBelow=2;old.pressureBelow=2;s.smoothedPressure=v;break;case 3:x.flowAbove=2;old.flowAbove=2;s.smoothedPumpFlow=v;break;case 4:x.flowBelow=2;old.flowBelow=2;s.smoothedPumpFlow=v;break;case 5:x.weight=2;old.weight=2;s.shotWeight=v;break;case 6:x.water=2;old.waterPumpedInPhase=2;s.waterPumped=v;break;}
        LegacyProgram e(limits);BrewCommand c;assert(e.load(p)&&e.begin(0));assert(e.step(t*1000ULL,{s.smoothedPressure,s.smoothedPumpFlow,s.shotWeight,s.waterPumped},c)==ProgramState::Running);assert((e.index()==1)==old.isReached(s,t,{}));++threshold;
    }
    // Compare global predictive stop over valid nonnegative flow and dose.
    unsigned global=0;
    for(unsigned t:{999u,1000u,2000u})for(unsigned flow=1;flow<=8;++flow)for(unsigned weight=0;weight<=40;++weight){
        Program p{};p.count=1;p.phases[0].end=2;p.stop.weight=10;
        GlobalStopConditions original{};original.weight=10;SensorState s{};s.smoothedPumpFlow=float(flow)/2;s.shotWeight=float(weight)/4;
        LegacyProgram e(limits);BrewCommand c;assert(e.load(p)&&e.begin(0));const bool done=e.step(t*1000ULL,{0,s.smoothedPumpFlow,s.shotWeight,0},c)==ProgramState::Finished;assert(done==original.isReached(s,t));++global;
    }
    Program p{};p.count=1;p.phases[0].end=2;p.stop.weight=10;BrewCommand c;LegacyProgram e(limits);assert(e.load(p)&&e.begin(0));assert(e.step(1000000,{0,0,11,0},c)==ProgramState::Finished); // intentional zero-flow overshoot correction
    assert(e.begin(2000000));assert(!e.load(p));assert(e.step(1999999,{},c)==ProgramState::Fault);assert(e.begin(3000000));assert(e.step(3000000,{0,NAN,0,0},c)==ProgramState::Fault);
    p.count=Program::Capacity;for(auto& x:p.phases){x.stop.timeMs=0;}assert(e.load(p)&&e.begin(0));assert(e.step(0,{},c)==ProgramState::Finished);assert(e.step(1000,{},c)==ProgramState::Finished);
    p.count=0;assert(!e.load(p));p.count=1;p.phases[0].end=NAN;assert(!e.load(p));p.phases[0].end=13;assert(!e.load(p));p.phases[0].end=2;p.phases[0].curve=static_cast<Curve>(99);assert(!e.load(p));
    std::cout<<"PASS: "<<comparisons<<" exact legacy phase target/index comparisons, "<<threshold<<" threshold comparisons, "<<global<<" global stop comparisons; bounded completion, immutable program and invalid data checks\n";
}
