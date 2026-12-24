#include "OperationalPumpService.h"
#include "RuntimeStorageHandoff.h"
#include "ShadowTransaction.h"
#include "../sdk_probe/src/legacy_startup_defaults.h"
#include <cassert>
#include <cstdlib>
#include <iostream>
#include <vector>
using namespace gaggia::target;using namespace gaggia::target::wizard;using namespace gaggia::control;using namespace gaggia::simulation;
// Host only: physical sink feedback is simulated. Actual timing engine and
// controller mode run unchanged; no real electrical or hydraulic approval.
struct Slots {
    std::vector<uint8_t> bytes[2];unsigned writes=0;bool fail=false;
    SlotRead read(int n,uint8_t* out,size_t cap,size_t& size){size=bytes[n].size();if(!size)return SlotRead::Missing;if(size>cap)return SlotRead::Invalid;std::memcpy(out,bytes[n].data(),size);return SlotRead::Ok;}
    SlotMatch matches(int n,const uint8_t* b,size_t size){return bytes[n].size()==size&&!std::memcmp(b,bytes[n].data(),size)?SlotMatch::Equal:SlotMatch::Different;}
    bool write(int n,const uint8_t* b,size_t size){if(fail)return false;++writes;bytes[n].assign(b,b+size);return true;}
};
static MachineSettings settings(unsigned rate){return {{1,170,-.2f,12,150000,30000,20000,20000,180000000},{rate==50||rate==100?50u:60u,.27f,-.2f,12},50000,120000,{12,12,100,200,180000},{93,140,11,2,3,100,2,4,true,true,200000},{3000000,8000000,1000000,85,4},50000};}
// Use the exact production factory coefficient and thermal defaults, but
// retain a synthetic host-only operating envelope. A warm simulated boiler
// permits startup without asserting any actual fill or hardware evidence.
static MachineSettings factoryFixture(unsigned rate){
    auto conf=settings(rate);const auto factory=factoryPlatformDefaults();
    conf.calibration=factory.calibration;conf.calibration.minPressure=-.2f;conf.calibration.maxPressure=10.5f;
    conf.policy.maxPressure=10.5f;conf.phaseLimits.pressure=10;
    conf.thermal=factory.thermal;conf.requireLocalFill=factory.requireLocalFill;
    return conf;
}
static OperationalPumpPolicy policy(unsigned rate){OperationalPumpPolicy p{};p.reviewed=p.estimatorReviewed=true;p.evidence={20,5000,40000000,2000000,20000,-.1,.8,1,2000,.01,.7,1.3,2,8,.03,.025,.08};p.edgeRate=rate;p.demands={25,50,75};p.primeDemand=25;p.primeClicks=20;p.hardClicks=5000;p.stageUs=35000000;p.primeUs=5000000;p.sampleUs=1000000;p.settleUs=200000;p.waitUs=60000000;p.sessionUs=600000000;p.maxTemperature=40;p.referencePressure=.2f;return p;}
struct Rig {
    MachineSettings conf;OperationalPumpPolicy pol;OperationalPumpService service;Slots& slots;
    MachineShadow machine;ShadowPump pump;LineTiming timing{};RuntimeStorageHandoff storage;
    uint64_t now=0,edge=0,alarm=UINT64_MAX,control=0,lastPoll=0;bool brew=false,steam=false,physical=true,dropContact=false;float temp=30,pressure=.2f;
    bool granted=false;char out[9600]{};uint64_t stageStart=0,stageClicks=0;unsigned checks=0;
    explicit Rig(unsigned rate,Slots& s,bool factory=false):conf(factory?factoryFixture(rate):settings(rate)),pol(policy(factory?0:rate)),service(pol,conf.calibration),slots(s),machine(conf){
        if(factory)temp=90; // simulated warm boot; no physical water-level claim
        assert(pol.valid(conf));auto r=service.boot(slots,{true,true,true});assert(r==JournalResult::Ok||r==JournalResult::Empty);assert(machine.installDeliveryCurve(service.curve()));
        assert(timingFor(rate,timing));assert(pump.reset(0));for(int i=0;i<33;++i){now+=timing.nominalUs;pump.edge(now,[](uint64_t){return true;});}edge=now+timing.nominalUs;control=now;
        Program p{};p.count=1;p.phases[0].end=2;p.phases[0].stop.timeMs=1000;assert(machine.load(p));
        for(unsigned i=0;i<3000&&machine.view().mode!=MachineMode::Idle;++i)step();
        assert(machine.view().mode==MachineMode::Idle);if(factory)temp=30;run(100000);
    }
    void step(){
        now=std::min({edge,alarm,control});if(now==alarm){pump.expired(now);alarm=UINT64_MAX;}if(now==edge){pump.edge(now,[](uint64_t){return true;});if(pump.stats().pending)alarm=now+timing.gateUs;edge+=timing.nominalUs;}
        if(now!=control)return;
        MachineInput in{{temp,now,true},{pressure,now,true},Selection::None,brew,steam};auto st=pump.stats();
        const bool off=!granted&&!st.pending&&!st.logicalGate;
        auto m=service.link().step(now,in,machine.view(),conf.policy,st,physical,off);in.pumpMaintenance=m;
        ShadowTransaction tx(now,st);const bool save=storage.requested();if(save)machine.requestSave();machine.tick(now,in,tx,save);pump.setCountCeiling(m.run?m.countCeiling:0);assert(tx.commit(now,conf.policy.maxControlGap,pump));
        const auto grant=machine.view().grant;granted=grant.allowed;if(machine.view().mode==MachineMode::PumpMaintenance){assert(!grant.demand.heat);if(grant.demand.pump){assert(!brew&&!steam&&grant.demand.valve&&m.run);assert(pump.stats().activations<=m.countCeiling);++checks;}}
        if(save&&!grant.allowed&&!pump.stats().pending&&!pump.stats().logicalGate&&machine.beginStorage(now,pump,true))assert(storage.entered());
        control+=5000;
        if(now-lastPoll>=20000){lastPoll=now;service.poll(now,true);}
    }
    void run(uint64_t duration){const auto end=now+duration;while(now<end)step();}
    unsigned call(std::string_view suffix={},std::string_view body={},bool write=false,VerifiedAccess access={true,true,true,true,true}){std::string path="/api/v1/calibration/automated";path+=suffix;return service.handle({write?ApiMethod::Post:ApiMethod::Get,path,suffix=="/measurement"?"application/json":"application/octet-stream",body},access,now,true,out,sizeof out).status;}
    std::string token(){return std::to_string(service.sessionId())+" "+std::to_string(service.snapshot().ticket);}
    void wait(SequenceState want){for(unsigned i=0;i<6000&&service.snapshot().state!=want;++i){if(!service.active())break;run(20000);if(!dropContact&&i%20==0)assert(call()==200);}if(service.snapshot().state!=want){call();std::cerr<<"want "<<int(want)<<" got "<<int(service.snapshot().state)<<" at "<<now<<" "<<out<<"\n";}assert(service.snapshot().state==want);}
    void start(bool advanced){assert(call("/start",advanced?"advanced":"quick",true,{true,true,true,true,false})==403);assert(call("/start",advanced?"advanced":"quick",true)==200);wait(SequenceState::AwaitReady);}
    void ready(){const auto s=service.snapshot();assert(s.state==SequenceState::AwaitReady);const auto t=token();assert(call("/ready",t,true)==200);stageStart=pump.stats().activations;run(100000);assert(pump.stats().activations==stageStart);assert(!service.localConfirm(now,s.session,s.ticket+1,now));assert(!service.localConfirm(now,s.session,s.ticket,0));assert(service.localConfirm(now,s.session,s.ticket,now));stageClicks=service.snapshot().targetClicks;assert(stageClicks);}
    void all(bool advanced,bool bad=false,double factor=.85){start(advanced);const unsigned stages=advanced?13:3;for(unsigned i=0;i<stages;++i){wait(SequenceState::AwaitReady);assert(service.snapshot().index==i);ready();if(!i){wait(SequenceState::AwaitReady);assert(pump.stats().activations-stageStart==stageClicks);continue;}wait(SequenceState::AwaitMeasurement);assert(pump.stats().activations-stageStart==stageClicks);run(100000);const double actual=double(stageClicks)*PumpRegulation(conf.calibration).perClick(pressure).value*(bad&&i==stages-1?1.2:factor);char body[256];std::snprintf(body,sizeof body,"[\"%u\",\"%llu\",1,0,%.8f,0,0.01,20,0.1,0.001]",service.sessionId(),static_cast<unsigned long long>(service.snapshot().ticket),actual);const auto status=call("/measurement",body,true);if(status!=200)std::cerr<<"measurement "<<status<<" "<<out<<"\n";assert(status==200);}wait(bad?SequenceState::Failed:SequenceState::PreviewDone);}
    void verify(bool bad){assert(call("/start","verify",true)==200);wait(SequenceState::AwaitReady);assert(service.snapshot().total==2);ready();wait(SequenceState::AwaitReady);ready();wait(SequenceState::AwaitMeasurement);run(100000);char body[256];const double actual=double(stageClicks)*PumpRegulation(conf.calibration).perClick(pressure).value*(bad?1.2:.85);std::snprintf(body,sizeof body,"[\"%u\",\"%llu\",1,0,%.8f,0,0.01,20,0.1,0.001]",service.sessionId(),static_cast<unsigned long long>(service.snapshot().ticket),actual);assert(call("/measurement",body,true)==200);wait(bad?SequenceState::Failed:SequenceState::PreviewDone);assert(call("/save",token(),true)==409);assert(call("/cancel",token(),true)==200);run(100000);}
    void restore(const char* generation,bool ok){const auto clicks=pump.stats().activations;assert(call("/restore",generation,true)==200);for(unsigned i=0;i<100&&!service.savePending();++i)run(20000);assert(service.savePending());commit(ok);assert(pump.stats().activations==clicks);run(100000);}
    void save(bool ok){assert(call("/save",token(),true)==200);commit(ok);}
    void commit(bool ok){assert(service.savePending());assert(storage.request());for(unsigned i=0;i<100&&storage.state()!=StorageHandoffState::Active;++i)run(20000);assert(storage.state()==StorageHandoffState::Active);run(100000);const auto r=service.write(slots,{true,true,true,machine.view()},now);assert((r==JournalResult::Ok)==ok);if(ok)assert(machine.installDeliveryCurve(service.curve()));assert(machine.endStorage(true,ok));assert(storage.complete(ok));assert(storage.acknowledge(ok));service.storageFinished(ok);assert(storage.clear());assert(!service.active());}
};
int main(){
    // First installation of the 60 Hz nominal baseline: no correction record,
    // normal simulated startup, optional Quick/Advanced, save and reboot.
    for(unsigned rate:{60u,120u})for(bool advanced:{false,true}){
        Slots slots;Rig r(rate,slots,true);
        assert(r.conf.calibration.zeroFlowPerClick==factoryPlatformDefaults().calibration.zeroFlowPerClick);
        assert(!r.machine.deliveryCalibrationRevision()&&!slots.writes&&r.pol.edgeRate==0);
        r.all(advanced);r.save(true);assert(slots.writes==1&&r.machine.deliveryCalibrationRevision()==2);
        Rig reload(rate,slots,true);assert(reload.machine.deliveryCalibrationRevision()==2);
        assert(sameBaseline(reload.service.curve().baseline,r.conf.calibration));
    }
    {Slots slots;Rig single(60,slots,true);single.all(false);single.save(true);
        Rig doubleEdge(120,slots,true);const auto curve=doubleEdge.service.curve();
        assert(curve.revision==2&&curve.edgeRate==60&&curve.correction(30,.2,120)==1.);
        assert(doubleEdge.call("/start","quick",true)==409); // old evidence belongs to the other edge rate
        doubleEdge.restore("1",true);doubleEdge.all(false);doubleEdge.save(true);
        assert(doubleEdge.service.curve().edgeRate==120);
    }
    std::cout<<"Factory 60 Hz nominal startup and four optional calibration sessions: exact baseline, durable save and reboot passed. Host simulation only.\n";
    for(unsigned rate:{50u,60u,100u,120u})for(bool advanced:{false,true}){
        Slots slots;Rig r(rate,slots);r.all(advanced);r.save(true);assert(slots.writes==1&&r.machine.deliveryCalibrationRevision()==2&&r.checks);
        Rig reload(rate,slots);assert(reload.machine.deliveryCalibrationRevision()==2&&reload.service.curve().revision==2);
    }
    {Slots slots;Rig r(60,slots);r.all(false,true);assert(r.call("/save",r.token(),true)==409&&slots.writes==0);assert(r.call("/cancel",r.token(),true)==200);r.run(100000);assert(!r.service.active()&&!r.machine.deliveryCalibrationRevision());}
    {Slots slots;Rig r(60,slots);r.all(false);slots.fail=true;r.save(false);assert(!slots.writes&&!r.machine.deliveryCalibrationRevision());}
    for(unsigned fault=0;fault<4;++fault){Slots slots;Rig r(60,slots);r.start(false);r.ready();r.run(100000);if(fault==0)r.brew=true;else if(fault==1)r.physical=false;else if(fault==2)r.pressure=2;else r.temp=60;r.run(50000);assert(!r.service.active()&&!r.machine.view().grant.demand.pump&&!slots.writes);}
    {Slots slots;Rig r(60,slots);r.start(false);r.ready();r.run(100000);assert(r.call("/cancel",r.token(),true)==200);r.run(50000);assert(!r.service.active()&&!r.machine.view().grant.demand.pump&&!slots.writes);}
    {Slots slots;Rig r(60,slots);r.start(false);r.ready();r.run(5200000);assert(!r.service.active()&&!r.machine.view().grant.demand.pump&&!slots.writes);}
    for(unsigned rate:{50u,60u,100u,120u}){Slots slots;Rig r(rate,slots);r.verify(true);assert(!slots.writes);r.all(false);r.save(true);r.run(100000);r.verify(false);r.verify(true);assert(slots.writes==1);assert(r.call("/restore","0",true)==409);assert(r.call("/restore","1",true,{true,true,true,true,false})==403);r.restore("1",true);assert(!r.machine.deliveryCalibrationRevision()&&slots.writes==2);Rig reload(rate,slots);assert(!reload.machine.deliveryCalibrationRevision());reload.restore("2",true);assert(reload.machine.deliveryCalibrationRevision()==2);Rig again(rate,slots);assert(again.machine.deliveryCalibrationRevision()==2);slots.fail=true;again.restore("3",false);assert(again.machine.deliveryCalibrationRevision()==2);}
    {Slots slots;Rig r(60,slots);r.all(false);r.save(true);r.run(100000);const auto prior=r.service.curve();r.all(false,false,.95);r.save(true);r.run(100000);assert(r.service.curve().revision==3&&r.service.curve().factors!=prior.factors);r.restore("2",true);assert(r.service.curve().revision==2&&r.service.curve().factors==prior.factors);Rig reload(60,slots);assert(reload.service.curve().revision==2&&reload.service.curve().factors==prior.factors);}
    std::cout<<"Operational controller host path: standalone verify and rollback (factory and previous learned model), no rollback pulses, durable reload; 8 Quick/Advanced sessions, exact count caps, local confirmation, durable reload, failed measurement and I/O, switch/sensor/output faults, cancel and inactivity passed.\n";
}
