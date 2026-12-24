#include "MachineShadow.h"
#include "RuntimeStorageHandoff.h"
#include "HmiAutoStopBridge.h"
#include "DisplayOutput.h"
#include "ShadowTransaction.h"
#include <cassert>
#include <iostream>
using namespace gaggia::target;using namespace gaggia::control;using namespace gaggia::simulation;
struct Rig {
    static MachineSettings settings(unsigned rate){return {{1,170,-.2f,12,150000,30000,20000,20000,180000000},{rate==50||rate==100?50u:60u,.27f,-.2f,12},50000,120000,{12,12,100,200,180000},{93,140,11,2,3,100,2,4,true,true,200000},{3000000,8000000,1000000,85,4},50000};}
    LineTiming timing{};ShadowPump pump;MachineShadow machine;LocalInputs switches{10000};
    uint64_t now=0,edge=0,alarm=UINT64_MAX,control=0,cycles=0;bool brew=false,steam=false,display=false,network=false,saveWindow=false,invalid=false,transport=false;float temperature=30,pressure=0;
    explicit Rig(unsigned rate,bool adaptive=false,bool localFill=false,float offset=0):machine([&](){auto s=settings(rate);s.thermal.brewOffset=offset;s.requireLocalFill=localFill;if(adaptive)s.adaptiveRelief={true,.7f,.4f,2.f,1.f,100.f,0.f,10000,12000,20000,2,0};return s;}()){
        assert(timingFor(rate,timing));assert(pump.reset(0));auto arm=[](uint64_t){return true;};for(int i=0;i<33;++i){now+=timing.nominalUs;pump.edge(now,arm);}
        edge=now+timing.nominalUs;control=now;
        Program p{};p.count=2;p.phases[0].end=2;p.phases[0].stop.timeMs=500;p.phases[1].end=3;p.phases[1].stop.timeMs=1000;assert(machine.load(p));
    }
    MachineView view()const{return machine.view();}
    Demand demand()const{return atTime(view().grant,now);}
    void step(){now=std::min({edge,alarm,control});if(now==alarm){pump.expired(now);alarm=UINT64_MAX;}if(now==edge){pump.edge(now,[](uint64_t){return true;});if(pump.stats().pending)alarm=now+timing.gateUs;edge+=timing.nominalUs;}
        if(now==control){auto sel=switches.sample(now,brew,steam,false);MachineInput in{{temperature,now,true},{pressure,now,!invalid,transport?SampleFailure::Transport:SampleFailure::None},sel,brew,steam,false,false,display,network};ShadowTransaction tx(now,pump.stats());machine.tick(now,in,tx,saveWindow);assert(tx.commit(now,20000,pump));control+=5000;++cycles;}
        assert(pump.stats().fault==ShadowFault::None);
    }
    void run(uint64_t duration){auto end=now+duration;while(now<end)step();}
    void until(MachineMode mode,uint64_t max=100000){auto end=now+max;while(view().mode!=mode&&now<end)step();if(view().mode!=mode)std::cerr<<"Expected mode "<<int(mode)<<" actual "<<int(view().mode)<<" fault "<<int(view().fault)<<" phase "<<machine.phase()<<" at "<<now<<"\n";assert(view().mode==mode);}
};
static void reliefIntegration(){
    for(unsigned rate:{50u,60u,100u,120u}){
        Rig r(rate);r.temperature=93;r.pressure=2;r.until(MachineMode::Idle);
        for(int i=0;i<4;++i){r.run(31000000);assert(!r.view().relief.active&&r.view().relief.countdown==-1&&!r.demand().valve);}
        r.pressure=0;r.brew=true;r.until(MachineMode::Brew);assert(!r.view().relief.active);
        r.brew=false;r.until(MachineMode::Idle);assert(!r.view().relief.active);
    }
    std::cout<<"Legacy idle relief absent; brew still available: 4/4 passed\n";
}
static void adaptiveIntegration(){
    for(unsigned rate:{50u,60u,100u,120u}){
        Rig r(rate,true);r.temperature=90;r.pressure=1;r.until(MachineMode::Idle);r.run(31000000);assert(!r.view().relief.active&&!r.view().relief.inhibitHeat&&!r.demand().valve);
        r.temperature=93;r.run(15000);assert(r.view().relief.active&&r.demand().valve&&!r.demand().heat&&!r.demand().pump);
        assert(r.view().grant.expires-r.view().grant.issued<=r.view().relief.remainingUs);
        r.brew=true;r.run(5000);assert(!r.view().relief.active&&!r.demand().valve);r.until(MachineMode::Brew);r.run(20000);assert(r.view().mode==MachineMode::Brew&&!r.view().relief.active);
        Rig corrected(rate,true,false,8);corrected.temperature=90;corrected.pressure=1;corrected.until(MachineMode::Idle);corrected.run(50000);
        assert(!corrected.view().relief.active&&!corrected.demand().valve);
        corrected.temperature=101;corrected.run(15000);assert(corrected.view().relief.active&&corrected.demand().valve&&!corrected.demand().pump&&!corrected.demand().heat);
        Rig routine(rate,true);routine.temperature=93;routine.pressure=1;routine.until(MachineMode::Idle);routine.run(150000);assert(routine.view().relief.routineExhausted&&!routine.view().relief.inhibitHeat&&!routine.demand().valve);
        assert(!popupFrame(routine.view()).size&&routine.view().reliefDiagnostics.routineExhaustions==1);
        routine.brew=true;routine.until(MachineMode::Brew);routine.run(20000);assert(routine.view().mode==MachineMode::Brew&&routine.demand().pump>0);
        Rig high(rate,true);high.temperature=90;high.pressure=2.1f;high.until(MachineMode::Idle);high.run(5000);assert(high.view().relief.active&&!high.demand().heat);
        high.run(150000);assert(high.view().relief.highIdlePressure&&!high.demand().heat&&!high.demand().valve);
        high.pressure=0;high.run(100000);assert(!high.view().relief.highIdlePressure);
        Rig hot(rate,true);hot.temperature=101;hot.pressure=2.1f;hot.until(MachineMode::Idle);hot.run(50000);assert(hot.view().relief.highIdlePressure&&!hot.demand().heat&&!hot.demand().valve);
        hot.brew=true;hot.run(20000);assert(hot.view().mode==MachineMode::WaitRelease&&!hot.demand().pump);
        assert(hot.view().relief.highIdlePressure&&popupFrame(hot.view()).size);
        Rig manual(rate,true);manual.temperature=90;manual.pressure=1;manual.until(MachineMode::Idle);manual.run(50000);
        manual.pressure=.1f;manual.temperature=93;manual.run(100000);
        assert(!manual.view().relief.active&&!manual.demand().valve&&!popupFrame(manual.view()).size&&manual.view().reliefDiagnostics.routineStarts==0);
        manual.brew=true;manual.until(MachineMode::Brew);manual.run(20000);assert(manual.view().mode==MachineMode::Brew&&manual.demand().pump>0);
        Rig recovered(rate,true);recovered.temperature=93;recovered.pressure=1;recovered.until(MachineMode::Idle);recovered.run(150000);
        assert(recovered.view().relief.routineExhausted);recovered.pressure=.1f;recovered.run(100000);
        assert(!recovered.view().relief.routineExhausted&&!recovered.view().relief.active&&!popupFrame(recovered.view()).size);
        assert(recovered.view().reliefDiagnostics.routineExhaustions==1&&recovered.view().reliefDiagnostics.lowPressureRecoveries==1);
        recovered.brew=true;recovered.until(MachineMode::Brew);recovered.run(20000);assert(recovered.demand().pump>0&&recovered.view().reliefDiagnostics.routineExhaustions==1);
        Rig sensor(rate,true);sensor.temperature=93;sensor.pressure=1;sensor.until(MachineMode::Idle);sensor.run(15000);assert(sensor.view().relief.active);sensor.invalid=true;sensor.run(5000);assert(sensor.view().mode==MachineMode::Recover&&!sensor.demand().valve);
    }
    std::cout<<"WP16 adaptive shadow integration: manual pressure reduction before ready and after exhaustion, silent advisory, persistent counters, held-switch high warning; 4/4 warmup deferral, ready relief, lease cap, brew preemption, high-pressure guard, bounded retry, hot inhibit, sensor fault shutdown passed\n";
}
static void phaseProvenanceRecovery(){
    unsigned oldBoundary=0,mixed=0,whole=0,retained=0,heldIntervals=0;
    for(unsigned rate:{50u,60u,100u,120u}){
        Rig r(rate);r.temperature=93;r.pressure=3;r.until(MachineMode::Idle);r.run(30000);
        Program p{};p.count=3;p.phases[0].meta.pressureMode=true;p.phases[0].meta.preinfusionFinished=true;p.phases[0].start=2;p.phases[0].end=9;p.phases[0].curve=Curve::Linear;p.phases[0].transitionMs=500;p.phases[0].stop.timeMs=1000;
        p.phases[1].end=2;p.phases[1].restriction=9;p.phases[1].stop.timeMs=1000;
        p.phases[2].meta.pressureMode=true;p.phases[2].start=p.phases[2].end=p.phases[2].restriction=-1;p.phases[2].stop.timeMs=500;
        p.adaptive={0,3,100,500,.8f,3.5f,.5f,1.f};assert(r.machine.load(p));r.brew=true;r.until(MachineMode::Brew);
        uint64_t stamp=0;unsigned mask=0;bool boundary=false,first=false,second=false,heldInjected=false,heldSeen=false;
        while(r.machine.phase()<2){
            // Inject a single held-pressure release BEFORE the next flow
            // calculation; the interval must remain tainted after recovery.
            const auto phaseMs=r.machine.phaseElapsedMs();
            if(!heldInjected&&r.machine.phase()==0&&phaseMs==505){r.invalid=r.transport=true;r.run(5000);r.invalid=r.transport=false;heldInjected=true;}else r.step();
            const auto st=r.machine.flowStamp();if(st&&st!=stamp){stamp=st;const auto f=r.machine.flowPhase();if(heldInjected&&f.phase==0&&f.elapsedMs==550){assert(f.held);heldSeen=true;}if(r.machine.phase()==1&&f.phase==0){assert(f.elapsedMs==1000&&r.machine.previousPhaseElapsedMs()==1000&&f.wholePhase);boundary=true;}if(f.phase==1){if(!first){assert(!f.wholePhase);first=true;}else if(f.wholePhase)second=true;}}mask|=1u<<r.machine.phase();}
        assert((mask&3)==3&&boundary&&first&&second&&heldInjected&&heldSeen);++oldBoundary;++mixed;++whole;++heldIntervals;
        r.invalid=true;r.run(10000);assert(r.view().mode==MachineMode::Recover);r.invalid=false;r.brew=false;r.until(MachineMode::Idle);r.run(30000);assert(r.machine.adaptiveSelected()&&r.machine.selectedProgram().count==3&&r.machine.selectedProgram().phases[2].end==0);
        r.brew=true;r.until(MachineMode::Brew);r.until(MachineMode::ShotComplete,3000000);assert(!r.demand().pump);++retained;
    }
    std::cout<<oldBoundary<<" exact transition samples; "<<mixed<<" mixed-phase exclusions; "<<whole<<" restored whole-phase intervals; "<<retained<<" canonical recipe recovery and repeat extraction checks; "<<heldIntervals<<" held-pressure intervals excluded even after transport recovery.\n";
}
static void manualPressureIntegration(){
    for(unsigned rate:{50u,60u,100u,120u}){
        Rig r(rate);r.temperature=93;r.pressure=2;r.until(MachineMode::Idle);
        assert(!r.machine.selectManualPressure(0,2));assert(!r.machine.selectManualPressure(12,2));assert(!r.machine.selectManualPressure(6,13));assert(!r.machine.selectManualPressure(6,0));
        assert(r.machine.selectManualPressure(6,3));r.run(20000);assert(!r.demand().pump);
        r.brew=true;r.until(MachineMode::Brew);r.run(100000);assert(r.demand().pump>0);
        assert(!r.machine.adjustManual(2,0));assert(!r.machine.selectManualPressure(7,3));
        r.pressure=7;r.run(100000);assert(!r.demand().pump);
        r.brew=false;r.until(MachineMode::Idle);r.run(50000);assert(!r.demand().pump);
        assert(r.machine.selectManual(2,0));r.brew=true;r.until(MachineMode::Brew);r.run(100000);assert(r.demand().pump>0);
        r.invalid=true;r.run(10000);assert(r.view().mode==MachineMode::Recover&&!r.demand().pump);
    }
    std::cout<<"Manual pressure: 4 line rates, pressure regulation, release, mode switch and sensor fault shutdown passed (shadow).\n";
}
static void autoStopIntegration(){
    for(unsigned rate:{50u,60u,100u,120u}){
        Rig r(rate);r.temperature=93;r.pressure=2;r.until(MachineMode::Idle);r.run(30000);
        assert(r.machine.selectManual(3,9));
        MachineInput released{};
        assert(!r.machine.armAutomaticStop(AutoStopMode::Weight,40,released));
        assert(!r.machine.armAutomaticStop(AutoStopMode::Time,180,released));
        assert(!r.machine.armAutomaticStop(AutoStopMode::Volume,201,released));
        HmiAutoStopBridge bridge;HmiStopReceipt receipt{};uint32_t ticket=0,other=0;
        assert(bridge.submit({1,AutoStopMode::Time,1,r.now},ticket));
        assert(!bridge.submit({1,AutoStopMode::Time,2,r.now},other));
        bridge.consume(r.now+500001,r.machine,released);assert(bridge.take(receipt)&&receipt.ticket==ticket&&receipt.context==1&&receipt.outcome==HmiStopOutcome::Expired);
        assert(bridge.submit({2,AutoStopMode::Weight,40,r.now},ticket));bridge.consume(r.now,r.machine,released);assert(bridge.take(receipt)&&receipt.outcome==HmiStopOutcome::Rejected);
        assert(bridge.submit({3,AutoStopMode::Time,1,r.now},ticket));bridge.consume(r.now,r.machine,released);assert(bridge.take(receipt)&&receipt.ticket==ticket&&receipt.context==3&&receipt.outcome==HmiStopOutcome::Applied);
        assert(r.machine.armedStopMode()==AutoStopMode::Time&&r.machine.armedStopValue()==1);
        r.run(100000);assert(!r.demand().pump);
        r.brew=true;r.until(MachineMode::Brew);auto start=r.now;
        assert(r.machine.armedStopMode()==AutoStopMode::None&&r.machine.armedStopValue()==0);
        assert(!r.machine.armAutomaticStop(AutoStopMode::Time,2,released));
        r.until(MachineMode::ShotComplete,1100000);assert(r.now-start>=1000000&&r.now-start<=1005000&&!r.demand().pump);
        auto clicks=r.pump.stats().activations;r.run(200000);assert(r.pump.stats().activations==clicks);
        r.brew=false;r.until(MachineMode::Idle);r.run(30000);
        r.brew=true;r.until(MachineMode::Brew);r.run(1100000);assert(r.view().mode==MachineMode::Brew); // one shot only
        r.brew=false;r.until(MachineMode::Idle);r.run(30000);
        assert(r.machine.armAutomaticStop(AutoStopMode::Volume,1,released));
        r.brew=true;r.until(MachineMode::Brew);r.until(MachineMode::ShotComplete,4000000);assert(r.machine.estimate().water>=1&&!r.demand().pump);
        r.brew=false;r.until(MachineMode::Idle);r.run(30000);
        assert(r.machine.armAutomaticStop(AutoStopMode::Time,2,released));
        r.brew=true;r.until(MachineMode::Brew);r.run(50000);r.brew=false;r.until(MachineMode::Idle);r.run(30000);assert(!r.demand().pump);
        assert(r.machine.armAutomaticStop(AutoStopMode::Time,1,released));
        r.brew=true;r.until(MachineMode::Brew);r.invalid=true;r.run(10000);assert(r.view().mode==MachineMode::Recover&&!r.demand().pump);
        Rig prof(rate);prof.temperature=93;prof.pressure=2;prof.until(MachineMode::Idle);prof.run(30000);
        assert(prof.machine.armAutomaticStop(AutoStopMode::Time,1,released));
        prof.brew=true;prof.until(MachineMode::Brew);start=prof.now;
        prof.until(MachineMode::ShotComplete,1100000);assert(prof.now-start>=1000000&&prof.now-start<=1005000&&!prof.demand().pump);
        prof.brew=false;prof.until(MachineMode::Idle);prof.run(30000);
        assert(prof.machine.armAutomaticStop(AutoStopMode::Time,5,released));
        prof.brew=true;prof.until(MachineMode::Brew);start=prof.now;
        prof.until(MachineMode::ShotComplete,1600000);assert(prof.now-start<5000000&&!prof.demand().pump); // native completion wins
    }
    std::cout<<"Auto-stop shadow integration: 4 line rates, time/volume completion, held-switch nonrestart, one-shot arming, local Done bridge receipts/expiry, physical release, profile precedence and sensor shutdown passed.\n";
}
static void storageHandoffIntegration(){
    for(unsigned rate:{50u,60u,100u,120u}){
        Rig r(rate);r.temperature=93;r.until(MachineMode::Idle);RuntimeStorageHandoff h;
        assert(!h.entered()&&!h.complete(true)&&!h.acknowledge(true));assert(h.request()&&!h.request());
        r.machine.requestSave();r.saveWindow=true;r.run(30000);assert(r.machine.beginStorage(r.now,r.pump,true)&&h.entered());
        assert(!h.cancel()&&!h.acknowledge(true));r.brew=true;r.run(50000);assert(r.view().mode==MachineMode::Storage&&!r.view().grant.allowed);
        assert(h.complete(true)&&!h.complete(true));assert(r.machine.endStorage(true,true));r.run(50000);assert(h.acknowledge(true)&&h.state()==StorageHandoffState::FinishedOk&&r.view().mode==MachineMode::WaitRelease&&!r.demand().pump);assert(h.clear());
        r.brew=false;r.until(MachineMode::Idle);assert(h.request()&&h.cancel()&&!h.entered());assert(h.acknowledge(false)&&h.state()==StorageHandoffState::FinishedFailed&&h.clear());
        assert(h.request());r.machine.requestSave();r.run(30000);assert(r.machine.beginStorage(r.now,r.pump,true)&&h.entered());assert(h.complete(false));assert(r.machine.endStorage(true,false));r.run(30000);assert(h.acknowledge(true)&&h.state()==StorageHandoffState::FinishedFailed&&r.view().savePending);assert(h.clear());
    }
    std::cout<<"PASS: storage handoff admission, cancellation, I/O completion, failure and held-switch release interlock across four line rates. No physical inhibit asserted.\n";
}
static void explicitColdFill(){
    for(unsigned rate:{50u,60u,100u,120u}){
        Rig r(rate,false,true);r.run(10000000);assert(r.view().mode==MachineMode::Startup&&r.view().startupAwaitingFill&&!r.demand().pump&&!r.demand().heat&&!r.demand().valve&&r.pump.stats().activations==0);
        r.machine.requestSave();r.saveWindow=true;r.run(20000);while(r.now+5000!=r.control)r.step();assert(r.machine.beginStorage(r.now,r.pump,true,true));assert(r.machine.pressureCalibrationChanged());assert(r.machine.endStorage(true,true));r.saveWindow=false;r.run(100000);assert(r.view().mode==MachineMode::Startup&&r.view().startupAwaitingFill&&!r.demand().pump&&!r.demand().heat);
        r.brew=true;r.run(100000);assert(r.view().notice==ReleaseNotice::ReleaseForFill&&!r.demand().pump&&!r.demand().heat);r.brew=false;r.run(2900000);assert(!r.demand().pump&&!r.demand().heat);r.run(200000);assert(r.demand().pump>0&&r.demand().valve&&!r.demand().heat);r.brew=true;r.run(20000);assert(r.view().mode==MachineMode::Critical&&!r.demand().pump&&!r.demand().heat&&!r.demand().valve);
        Rig held(rate,false,true);held.brew=true;held.run(10000000);assert(!held.demand().pump&&!held.demand().heat);held.brew=false;held.run(10000000);assert(held.view().mode==MachineMode::Startup&&!held.demand().pump&&!held.demand().heat);
        Rig warm(rate,false,true);warm.temperature=90;warm.until(MachineMode::Idle);assert(warm.view().fillEnd==FillEnd::Warm&&!warm.demand().pump);
    }
    std::cout<<"Production cold fill: local release/press/release, no autonomous cold start, output-off startup tare, held switch denial, interruption fault and warm skip across four line rates.\n";
}
int main(){
    explicitColdFill();storageHandoffIntegration();autoStopIntegration();manualPressureIntegration();phaseProvenanceRecovery();reliefIntegration();adaptiveIntegration();uint64_t cycles=0;unsigned cold=0,shots=0,transitions=0,recoveries=0,storage=0,manual=0,interruptions=0;
    for(unsigned rate:{50u,60u,100u,120u}){
        Rig r(rate);r.brew=true;r.run(400000);assert(r.view().mode==MachineMode::Startup&&r.view().notice==ReleaseNotice::Brew&&!r.demand().pump);
        r.brew=false;r.run(20000);r.run(3000000);assert(r.view().mode==MachineMode::Startup&&r.demand().pump==35&&r.demand().valve&&!r.demand().heat);
        auto start=r.now;r.until(MachineMode::Idle,1200000);assert(r.now-start<1100000&&r.view().fillEnd==FillEnd::Stable);r.run(30000);assert(r.demand().heat&&!r.demand().pump);++cold;
        r.temperature=88;r.pressure=3;r.brew=true;r.until(MachineMode::Brew);r.run(100000);assert(r.view().mode==MachineMode::Brew&&r.machine.estimate().valid);r.machine.requestSave();r.saveWindow=true;
        r.display=true;r.network=true;r.run(200000);r.display=false;r.network=false;r.run(200000);assert(r.view().mode==MachineMode::Brew&&r.view().savePending);assert(!r.machine.beginStorage(r.now,r.pump,true));
        r.until(MachineMode::ShotComplete,2000000);auto clicks=r.pump.stats().activations;r.run(100000);assert(r.view().mode==MachineMode::ShotComplete&&r.view().notice==ReleaseNotice::ShotComplete&&!r.demand().pump&&r.pump.stats().activations==clicks);++shots;
        r.brew=false;r.until(MachineMode::Idle);r.run(30000);assert(!r.view().grant.allowed);assert(r.machine.beginStorage(r.now,r.pump,true));r.run(50000);assert(r.view().mode==MachineMode::Storage&&!r.demand().heat&&!r.demand().pump);assert(!r.machine.endStorage(false,true));assert(r.machine.endStorage(true,false));r.run(30000);assert(r.view().savePending);assert(r.machine.beginStorage(r.now,r.pump,true));assert(r.machine.endStorage(true,true));r.run(30000);assert(!r.view().savePending);++storage;r.saveWindow=false;
        r.temperature=100;r.pressure=1;r.steam=true;r.until(MachineMode::Steam);r.run(20000);assert(r.demand().heat&&r.demand().pump==3&&!r.demand().valve);
        r.brew=true;r.until(MachineMode::HotWater);r.run(20000);assert(r.demand().pump==80&&r.demand().heat&&!r.demand().valve);++transitions;
        r.temperature=106;r.run(20000);assert(r.demand().pump==80&&!r.demand().heat);
        r.brew=false;r.until(MachineMode::Steam);r.run(20000);assert(r.demand().pump==3);++transitions;
        r.pressure=4;r.run(250000);assert(r.view().steamTimedOut&&!r.demand().heat&&!r.demand().pump);r.steam=false;r.until(MachineMode::Idle);r.run(30000);assert(!r.view().steamTimedOut);
        r.temperature=93;r.pressure=3;r.brew=true;r.until(MachineMode::Brew);r.run(50000);r.invalid=true;r.transport=true;r.run(5000);assert(r.view().mode==MachineMode::Brew&&r.view().pressureHeld);r.invalid=false;r.transport=false;r.run(10000);assert(r.view().mode==MachineMode::Brew&&!r.view().pressureHeld);
        r.invalid=true;r.run(10000);assert(r.view().mode==MachineMode::Recover&&!r.demand().heat&&!r.demand().pump);r.invalid=false;r.run(150000);assert(r.view().mode==MachineMode::Recover);r.brew=false;r.until(MachineMode::Idle);r.run(30000);assert(r.view().fault==MachineFault::None);++recoveries;
        assert(r.machine.selectManual(2,-1));r.brew=true;r.until(MachineMode::Brew);r.run(100000);assert(r.machine.adjustManual(4,-1));r.run(100000);assert(r.view().mode==MachineMode::Brew&&r.demand().pump>0);r.brew=false;r.until(MachineMode::Idle);r.run(30000);++manual;
        // A brew intentionally switched to hot water cannot silently begin a
        // new recipe when steam is released with brew still held.
        r.brew=true;r.until(MachineMode::Brew);r.run(50000);r.steam=true;r.until(MachineMode::HotWater);r.run(50000);r.steam=false;r.until(MachineMode::WaitBrewRelease);r.run(50000);assert(r.view().notice==ReleaseNotice::Brew&&!r.demand().pump);r.brew=false;r.until(MachineMode::Idle);r.run(30000);++interruptions;
        // A storage lease cannot end while I/O is active or start a shot
        // requested during the write. Require a fresh physical release.
        r.machine.requestSave();r.saveWindow=true;r.run(20000);assert(r.machine.beginStorage(r.now,r.pump,true));r.brew=true;r.run(50000);assert(r.machine.endStorage(true,true));r.run(50000);assert(r.view().mode==MachineMode::WaitRelease&&!r.demand().pump);r.brew=false;r.until(MachineMode::Idle);r.run(30000);
        // A rejected commit must clear logical heat/valve as well as pump.
        r.machine.rejectCommit();r.run(20000);assert(r.view().mode==MachineMode::Critical&&!r.view().grant.allowed);
        cycles+=r.cycles;
        Rig warm(rate);warm.temperature=90;warm.run(30000);assert(warm.view().mode==MachineMode::Idle&&warm.view().fillEnd==FillEnd::Warm);
    }
    std::cout<<"PASS: "<<cold<<" held-switch cold starts with zero-rise refill and idle heat, "<<shots<<" complete profiles with display/network loss and queued save, "<<transitions<<" steam/hot-water transitions, "<<storage<<" storage retry cycles, "<<recoveries<<" sensor recoveries with no automatic restart, "<<manual<<" adjustable manual pulls, "<<interruptions<<" interrupted-brew nonrestart cases, 4 held-switch storage completions, 4 rejected-commit shutdowns, 4 warm starts, "<<cycles<<" integrated control releases\n";
}
