// WP12 executable compatibility gate. Reference is the actual compiled legacy
// phase profiler and pump math (B03 zero-pressure fix in a disposable copy).
// Shared synthetic sensor/estimator inputs isolate command/phase differences;
// this is not a second independent hydraulic or predictive-weight simulation.
#include "../target/LegacyProgram.h"
#include "../target/ShadowTransaction.h"
#include "profiling_phases.h"
#include "pump.h"
#include "PSM.h"
#include <algorithm>
#include <cassert>
#include <iostream>
using namespace gaggia::target;
using namespace gaggia::control;
using namespace gaggia::simulation;
constexpr Policy policy{1,150,-.2f,12,150000,50000,25000,25000,180000000};
constexpr PhaseLimits limits{12,12,100,2000,180000};
SessionInput sample(uint64_t now,bool held,float pressure){return {{93,now,true},{pressure,now,true},held?Selection::Brew:Selection::None,!held,false,false,false};}
struct Fixture {
    ShadowPump sh;gaggia::PsmCore ref;LineTiming timing{};uint64_t now=0,edge=0,alarm=UINT64_MAX,next=0,expectedCount=0;
    explicit Fixture(unsigned rate){assert(timingFor(rate,timing));assert(sh.reset(0));for(unsigned i=1;i<=33;++i){now=i*timing.nominalUs;sh.edge(now,[](uint64_t){return true;});}assert(sh.stats().rate==rate);assert(ref.configure(timing.divider));edge=now+timing.nominalUs;next=now;}
    bool advance(bool compare,bool healthy=true){now=std::min({edge,alarm,next});if(now==alarm){sh.expired(now);alarm=UINT64_MAX;}if(now==edge){sh.edge(now,[&](uint64_t width){assert(alarm==UINT64_MAX);alarm=now+width;return true;});if(compare){auto d=ref.acceptedEdge();expectedCount+=d.counted;assert(sh.stats().pending==d.enabled);assert(sh.stats().activations==expectedCount);}edge+=timing.nominalUs;}if(healthy)assert(sh.stats().fault==ShadowFault::None);return now==next;}
    template<class Controller> void commit(Controller& brew,ShadowTransaction& tx){assert(tx.commit(now,brew.maxPlanningUs(),sh));}
};
void stateFrom(const ShotEstimate& e,SensorState& s){s.smoothedPressure=e.pressure;s.smoothedPumpFlow=e.flow;s.pressureChangeSpeed=e.pressureSpeed;s.waterPumped=e.water;s.shotWeight=e.weight;}
unsigned legacyDemand(const BrewCommand& c,const ShotEstimate& e){SensorState s{};stateFrom(e,s);if(c.phase.pressureMode)setPumpPressure(c.target,c.restriction,s);else setPumpFlow(c.target,c.restriction,s);return psmHostLastDemand;}
int main(){uint64_t controls=0,edges=0;unsigned longShots=0,manualShots=0,profiles=0,delayCases=0,transientCases=0,invalidCases=0;
    for(unsigned rate:{50u,60u,100u,120u}){
        Fixture f(rate);const unsigned hz=rate/f.timing.divider;pumpInit(hz,.27f);
        // 75-second unrestricted pressure pull, above the earlier test's 60s
        // fixture limit. Then two multi-phase pulls in a separate owner.
        for(unsigned scenario=0;scenario<2;++scenario){
            Fixture q(rate);ProfileBrew brew(policy,{hz,.27f,-.2f,12},50000,150000,limits);Program p{};Profile oldProfile;
            p.count=scenario?3:1;
            for(size_t k=0;k<p.count;++k){auto& x=p.phases[k];x.meta.pressureMode=k!=1;x.start=x.meta.pressureMode?6:2;x.end=x.meta.pressureMode?9:3;x.restriction=k==1?8:-1;x.curve=Curve::Linear;x.transitionMs=scenario?1000:0;x.stop.timeMs=k+1==p.count?-1:1500;
                Phase a{};a.type=x.meta.pressureMode?PHASE_TYPE::PHASE_TYPE_PRESSURE:PHASE_TYPE::PHASE_TYPE_FLOW;a.target=Transition(x.start,x.end,static_cast<TransitionCurve>(x.curve),x.transitionMs);a.restriction=x.restriction;a.stopConditions.time=x.stop.timeMs;oldProfile.addPhase(a);}
            assert(brew.load(p));PhaseProfiler old(oldProfile);uint64_t start=0;bool held=false,done=false;const uint64_t duration=scenario?6000000:75000000;
            while(!done){if(!q.advance(true))continue;const float pressure=3.f+float((q.now/25000)%400)/100.f;
                if(start&&q.now-start>=duration)held=false;
                ShadowTransaction tx(q.now,q.sh.stats());brew.tick(q.now,sample(q.now,held,pressure),tx);q.commit(brew,tx);
                auto d=brew.demand(q.now);if(brew.state()==SessionState::Running){if(!start)start=q.now;auto e=brew.estimate();SensorState s{};stateFrom(e,s);old.updatePhase((q.now-start)/1000,s);assert(!old.isFinished());auto& ph=old.getCurrentPhase();BrewCommand c{};c.phase.pressureMode=ph.getType()==PHASE_TYPE::PHASE_TYPE_PRESSURE;c.target=ph.getTarget();c.restriction=ph.getRestriction();assert(brew.phase()==size_t(ph.getIndex()));assert(d.pump==legacyDemand(c,e)&&d.valve);++controls;}
                else {assert(d.pump==0&&!d.valve);if(start){assert(brew.state()==SessionState::Drain);done=true;}else{assert(brew.state()==SessionState::Ready);held=true;}}
                q.ref.setDemand(static_cast<unsigned>(d.pump));q.next+=5000;
            }
            assert(q.now-start==duration);edges+=q.expectedCount;if(scenario)++profiles;else ++longShots;
        }
        // Manual flow control: target changes at runtime, no profile required.
        BrewControl manual(policy,{hz,.27f,-.2f,12},50000,150000);bool held=false;uint64_t start=0;
        for(;;){if(!f.advance(true))continue;BrewCommand c{};c.target=float((f.now/500000)%5);c.restriction=0;const bool stop=start&&f.now-start>=6000000;if(stop)held=false;ShadowTransaction tx(f.now,f.sh.stats());manual.tick(f.now,sample(f.now,held,4),c,tx);f.commit(manual,tx);auto d=manual.demand(f.now);
            if(manual.state()==SessionState::Running){if(!start)start=f.now;assert(d.pump==legacyDemand(c,manual.estimate())&&d.valve);++controls;}
            else {assert(!d.pump&&!d.valve);if(stop){assert(manual.state()==SessionState::Drain);break;}assert(manual.state()==SessionState::Ready);held=true;}
            f.ref.setDemand(static_cast<unsigned>(d.pump));f.next+=5000;
        }
        edges+=f.expectedCount;++manualShots;
        // Intentional missed accounting slot: acquire current values once,
        // integrate the true interval; remain inside independent lease/gap.
        Fixture late(rate);BrewControl b(policy,{hz,.27f,-.2f,12},10000,100000);BrewCommand c{};c.target=2;held=false;start=0;bool injected=false;
        for(;;){if(!late.advance(false))continue;ShadowTransaction tx(late.now,late.sh.stats());b.tick(late.now,sample(late.now,held,4),c,tx);late.commit(b,tx);
            if(b.state()==SessionState::Ready){held=true;late.next+=5000;continue;}
            assert(b.state()==SessionState::Running&&b.estimate().valid);if(!start)start=late.now;
            if(!injected&&late.now-start==20000){late.next+=23000;injected=true;}
            else late.next+=5000;
            if(late.now-start>=200000){assert(injected&&b.estimate().clicks>0);break;}
        }++delayCases;
        // Exercise real mailbox -> brew -> shadow transaction. A known
        // transport interruption may use only the old fresh measurement;
        // unknown/integrity errors and actual freshness expiry still stop.
        for(unsigned fault=0;fault<4;++fault){
            Fixture bus(rate);BrewControl b2(policy,{hz,.27f,-.2f,12},50000,150000);BrewCommand c2{};c2.target=2;
            SampleReceiver receiver;uint64_t sequence=0;held=false;start=0;bool sawHold=false;
            for(;;){if(!bus.advance(false,fault==0))continue;auto i=sample(bus.now,held,4);const auto elapsed=start?bus.now-start:0;
                const bool missing=start&&elapsed>=10000&&(fault!=0||elapsed<25000);
                if(missing)i.pressure={0,bus.now,false,fault==1?SampleFailure::Integrity:fault==2?SampleFailure::None:SampleFailure::Transport};
                i.pressure=receiver.consume(bus.now,{++sequence,i.pressure});
                ShadowTransaction tx(bus.now,bus.sh.stats());b2.tick(bus.now,i,c2,tx);const bool committed=tx.commit(bus.now,b2.maxPlanningUs(),bus.sh);
                if(b2.state()==SessionState::Ready){assert(committed);held=true;}
                else if(b2.state()==SessionState::Running){assert(committed);if(!start)start=bus.now;if(missing){assert(b2.pressureHeld());sawHold=true;}else assert(!b2.pressureHeld());}
                else {assert(fault!=0&&start&&b2.state()==SessionState::Faulted);assert(!bus.sh.stats().logicalGate&&!b2.demand(bus.now).pump);if(fault==3)assert(sawHold&&elapsed<=55000);else assert(!sawHold&&elapsed==10000);++invalidCases;break;}
                bus.next+=5000;
                if(start&&elapsed>=200000){assert(fault==0&&sawHold&&b2.estimate().valid&&b2.estimate().clicks>0);++transientCases;break;}
            }
        }
    }
    std::cout<<"PASS: "<<controls<<" whole-shadow-extraction command/phase comparisons against compiled legacy, "<<edges<<" matched counted activations, "<<longShots<<" 75s unrestricted pressure pulls, "<<profiles<<" multi-phase pulls, "<<manualShots<<" changing manual flow pulls, "<<delayCases<<" bounded missed accounting slot cases, "<<transientCases<<" transient transport recoveries, "<<invalidCases<<" unknown/integrity/stale pressure shutdowns; shared estimator inputs, not physical validation\n";
}
