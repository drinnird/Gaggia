#include "AdaptiveRelief.h"
#include "DisplayOutput.h"
#include <cassert>
#include <iostream>
#include <limits>
using namespace gaggia::target;
// Synthetic fixture only, not appliance settings.
static constexpr AdaptiveReliefSettings config{true,.7f,.4f,2.f,1.f,100.f,0.f,10000,12000,20000,2,0};
struct Rig {
    AdaptiveRelief r{config};
    ReliefView at(uint64_t now,float p,float t,bool idle=true,bool released=true,float filter=-1,uint64_t sample=UINT64_MAX){return r.step(now,idle,released,p,filter<0?p:filter,t,93,12,sample==UINT64_MAX?now:sample);}
};
int main(){
    assert(config.valid(93,12));auto invalid=config;invalid.guardBar=12;assert(!invalid.valid(93,12));invalid=config;invalid.closeBar=.7f;assert(!invalid.valid(93,12));invalid=config;invalid.maxVentTemp=101;assert(!invalid.valid(93,12));invalid=config;invalid.pulseUs=0;assert(!invalid.valid(93,12));invalid=config;invalid.guardBar=std::numeric_limits<float>::infinity();assert(!invalid.valid(93,12));
    Rig a;unsigned newStarts=0;bool newActive=false;
    for(uint64_t now=0;now<=100000000;now+=10000){
        float temp=30.f+63.f*float(now)/100000000.f;float pressure=now%31000000<30500000?1.f:0.f;
        auto n=a.at(now,pressure,temp);
        newStarts+=n.active&&!newActive;newActive=n.active;
        assert(!n.active&&!n.inhibitHeat);
    }
    assert(newStarts==0);auto ready=a.at(100010000,1,93);assert(ready.active&&ready.remainingUs==12000);
    assert(a.at(100021999,1,93).remainingUs==1);assert(!a.at(100022000,1,93).active);
    assert(!a.at(100042000,1,93,true,true,1,100022000).active);
    assert(a.at(100043000,1,93).active);
    assert(!a.at(100055000,1,93).active);auto failed=a.at(100075000,1,93);assert(!failed.active&&failed.routineExhausted&&!failed.inhibitHeat);
    assert(!a.at(100076000,1,93,true,false).active);assert(a.at(100077000,1,93).routineExhausted&&!a.at(100077000,1,93).inhibitHeat);
    assert(!a.at(100078000,.2f,93).inhibitHeat);
    Rig b;auto guard=b.at(100,2,40,true,true,.3f);assert(guard.active&&guard.inhibitHeat);
    assert(!b.at(101,2,40,true,false).active);assert(b.at(102,2,40,true,false).inhibitHeat);
    assert(!b.at(30000,2,100).active&&b.at(30001,2,100).inhibitHeat);
    assert(!b.at(30002,.2f,100,true,true,2).active);assert(!b.at(30003,.2f,99).inhibitHeat);
    Rig c;assert(!c.at(1,3,93,false,false).inhibitHeat);assert(!c.at(10001,3,93,false,false).active);
    assert(!c.at(20001,1,93).active);assert(c.at(30001,1,93).active);assert(!c.at(30002,1,93,true,false).active);
    Rig d;assert(!d.at(0,1,93).active);assert(!d.at(9999,1,92).active);assert(!d.at(10000,1,93).active);assert(d.at(20000,1,93).active);
    assert(!d.at(20001,.2f,93).active);assert(!d.at(20002,.2f,93).routineExhausted);
    Rig e;assert(!e.at(10,1,93).active);assert(e.at(9,1,93).inputInvalid);assert(!e.at(8,1,93).active);
    assert(a.r.diagnostics().routineStarts==2&&a.r.diagnostics().routineExhaustions==1&&a.r.diagnostics().lowPressureRecoveries==1);
    // Manual pressure reduction before readiness: no automatic request, even
    // with a lagging pressure filter. No inference about the steam valve.
    Rig manual;assert(!manual.at(1,1,90).active);
    assert(!manual.at(20000,.2f,93,true,true,1).active);
    assert(!manual.at(30000,.2f,93,true,true,1).active);
    assert(!manual.at(40000,.2f,93,true,true,.2f).active);
    assert(manual.r.diagnostics().routineStarts==0);
    // Manual reduction during a pulse ends it immediately and does not
    // allow a stale post-pulse observation to reset the retry budget.
    assert(manual.at(50000,1,93).active);
    assert(!manual.at(51000,.2f,93,true,true,1).active);
    assert(!manual.at(71000,.2f,93,true,true,.2f,51000).active);
    assert(manual.r.diagnostics().lowPressureRecoveries==0);
    assert(!manual.at(72000,.2f,93).active);
    assert(manual.r.diagnostics().lowPressureRecoveries==1);
    // Exhaustion is diagnostic-only, but must not mask a later high guard.
    Rig escalation;escalation.at(0,1,93);assert(escalation.at(10000,1,93).active);
    assert(!escalation.at(22000,1,93).active);assert(escalation.at(42001,1,93).active);
    assert(!escalation.at(54001,1,93).active);auto exhausted=escalation.at(74002,1,93);
    assert(exhausted.routineExhausted&&!exhausted.highIdlePressure&&!exhausted.inhibitHeat);
    auto high=escalation.at(74003,2.1f,93);assert(high.active&&high.highIdlePressure&&high.inhibitHeat);
    assert(!escalation.at(86003,2.1f,93).active);assert(escalation.at(106004,2.1f,93).active);
    assert(!escalation.at(118004,2.1f,93).active);high=escalation.at(138005,2.1f,93);
    assert(!high.active&&high.highIdlePressure&&high.guardExhausted);
    assert(escalation.r.diagnostics().guardStarts==2&&escalation.r.diagnostics().guardExhaustions==1);
    assert(!escalation.at(138006,.2f,93).highIdlePressure);
    assert(escalation.r.diagnostics().routineExhaustions==1);
    MachineView v;v.mode=MachineMode::Idle;v.relief=exhausted;assert(!popupFrame(v).size);
    v.relief=high;auto frame=popupFrame(v);std::string msg(reinterpret_cast<const char*>(frame.bytes.data()),frame.size);assert(msg.find("High boiler pressure")!=std::string::npos);
    v.mode=MachineMode::WaitRelease;assert(popupFrame(v).size);
    v.mode=MachineMode::Brew;assert(!popupFrame(v).size);
    v={};v.mode=MachineMode::Idle;v.relief.inputInvalid=true;assert(!popupFrame(v).size);
    // Routine warning is a new cancellable advisory, not a guard delay.
    auto warnedConfig=config;warnedConfig.warningUs=3000000;
    AdaptiveRelief warned(warnedConfig);
    auto tick=[&](uint64_t n,float p,float t,bool released=true){return warned.step(n,true,released,p,p,t,93,12,n);};
    assert(tick(0,1,92).countdown==-1);
    assert(tick(10000,1,93).countdown==-1);
    auto w=tick(20000,1,93);assert(!w.active&&w.countdown==3);
    v={};v.mode=MachineMode::Idle;v.relief=w;auto popup=popupFrame(v);assert(std::string(reinterpret_cast<const char*>(popup.bytes.data()),popup.size).find("Relieving pressure in: 3")!=std::string::npos);
    assert(tick(1020000,1,93).countdown==2);
    assert(tick(2020000,1,93).countdown==1);
    assert(tick(3019999,1,93).countdown==1);
    assert(tick(3020000,1,93).active);
    // Blackpill-equivalent temperature convention: no cooling after warmup.
    AdaptiveRelief offset(warnedConfig);
    auto o=[&](uint64_t n,float p,float t){return offset.step(n,true,true,p,p,t,101,12,n,8);};
    assert(o(0,1,99).countdown==-1);
    assert(o(10000,1,101).countdown==-1);
    assert(o(20000,1,101).countdown==3);
    assert(o(3020000,1,101).active);
    assert(!o(3020001,1,108).active); // corrected 100 C still prohibits vent
    AdaptiveRelief offsetGuard(warnedConfig);
    auto og=[&](uint64_t n,float p,float t){return offsetGuard.step(n,true,true,p,p,t,101,12,n,8);};
    auto hotGuard=og(0,2.1f,101);assert(hotGuard.inhibitHeat&&!hotGuard.active&&hotGuard.countdown==-1);
    assert(og(10000,2.1f,99).active);
    AdaptiveRelief interrupted(warnedConfig);
    auto i=[&](uint64_t n,float p,bool released=true){return interrupted.step(n,true,released,p,p,93,93,12,n);};
    i(0,1);assert(i(10000,1).countdown==3);assert(i(10001,.1f).countdown==-1);
    assert(i(20000,1).countdown==3);assert(i(20001,1,false).countdown==-1);
    i(30000,1);assert(i(40000,1).countdown==3);
    auto g=i(40001,2.1f);assert(g.active&&g.inhibitHeat&&g.countdown==-1);
    std::cout<<"PASS: routine 3-second warning, manual/switch cancellation and immediate guard escalation\n";
    std::cout<<"WP16: manual pressure reduction before readiness and during request, fresh recovery, silent routine exhaustion, separate guard budget, high-only popup and lifetime counters passed\n";
    std::cout<<"PASS settings, readiness, hysteresis, raw guard, hot-vent inhibition, exact pulse budget, fresh post-pulse sample, bounded retry, recovery, local preemption, clock fault, popup warning\n";
    std::cout<<"Synthetic replay (not physical model): adaptive starts before target="<<newStarts<<"; ready relief exercised separately\n";
}
