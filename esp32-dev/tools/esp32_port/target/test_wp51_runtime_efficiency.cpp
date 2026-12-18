#include "Wp50PumpReference.h"
#include "TelemetryJson.h"
#include "ProfileSelection.h"
#include "ShadowTransaction.h"
#include <cassert>
#include <cstring>
#include <iostream>
#include <limits>
#include <random>
#include <chrono>
#include <string>
using namespace gaggia::target;
namespace ref=gaggia::wp50_reference;
using gaggia::control::Decoded;
static void equal(Decoded a,Decoded b){assert(a.valid==b.valid&&std::memcmp(&a.value,&b.value,sizeof(float))==0);}
static void equal(PumpDemand a,ref::PumpDemand b){assert(a.valid==b.valid&&a.percent==b.percent);}
static float raw(uint32_t x){float f;std::memcpy(&f,&x,sizeof f);return f;}
static void decisions(){
    std::mt19937 rng(0x51);size_t n=0;
    const float values[]={-std::numeric_limits<float>::infinity(),-1.f,-0.f,0.f,0.000001f,.1f,.5f,1.f,2.f,4.f,6.f,9.f,12.f,13.f,std::numeric_limits<float>::max(),std::numeric_limits<float>::infinity(),std::numeric_limits<float>::quiet_NaN()};
    for(unsigned hz:{0u,50u,60u,100u})for(float zero:{.045f,.046f,.27f,.4f,std::numeric_limits<float>::quiet_NaN()}){
        PumpRegulation p({hz,zero,-.2f,12});ref::PumpRegulation q({hz,zero,-.2f,12});
        for(unsigned i=0;i<25000;++i){
            auto pick=[&](){return i%4==0?values[rng()%(sizeof values/sizeof *values)]:i%4==1?raw(rng()):float(int(rng()%1601)-200)/100.f;};
            const auto target=pick(),restriction=pick(),pressure=pick(),flow=pick(),change=pick();
            equal(p.perClick(pressure),q.perClick(pressure));equal(p.cpsFor(target,pressure),q.cpsFor(target,pressure));
            equal(p.pressure(target,restriction,pressure,flow,change),q.pressure(target,restriction,pressure,flow,change));
            equal(p.flow(target,restriction,pressure,flow,change),q.flow(target,restriction,pressure,flow,change));n+=4;
        }
    }
    std::cout<<n<<" exact WP50/WP51 pump and polynomial comparisons; finite, saturation, raw float, NaN, infinity, invalid calibration and rate cases passed.\n";
}
static Program recipe(){Program p{};p.count=2;p.phases[0].meta.pressureMode=true;p.phases[0].meta.preinfusionFinished=true;p.phases[0].start=2;p.phases[0].end=9;p.phases[0].curve=Curve::Linear;p.phases[0].transitionMs=500;p.phases[0].stop.timeMs=1000;p.phases[1].end=2;p.phases[1].restriction=9;p.phases[1].stop.timeMs=1000;p.adaptive={0,3,100,500,.8f,3.5f,.5f,1.f};return p;}
static void sourceChecks(){
    constexpr PhaseLimits l{12,12,100,200,180000};const gaggia::control::Policy policy{1,170,-.2f,12,150000,30000,20000,20000,180000000};
    LegacyProgram p(l);assert(p.load(recipe())&&p.begin(1000000));BrewCommand cmd{};assert(p.step(1000000,{},cmd)==ProgramState::Running&&p.elapsedMs()==0);assert(p.step(1500000,{},cmd)==ProgramState::Running&&p.elapsedMs()==500);assert(p.step(2000000,{},cmd)==ProgramState::Running&&p.index()==1&&p.elapsedMs()==0);assert(p.step(2005000,{},cmd)==ProgramState::Running&&p.elapsedMs()==5);p.end();assert(!p.elapsedMs());
    for(unsigned rate:{50u,60u,100u,120u}){const unsigned hz=rate>=100?rate/2:rate;PumpRegulation pump({hz,.27f,-.2f,12});ShotEstimator e(120000,30000);assert(e.begin({1000000,20,true,rate},{3,1000000,true},pump));assert(!e.flowStamp());assert(e.pressure({3,1050000,true},pump)==false);assert(!e.flowStamp());assert(e.begin({1000000,20,true,rate},{3,1000000,true},pump));assert(e.pressure({3,1025000,true},pump));assert(e.pressure({3,1050000,true},pump));assert(e.flow({1050000,22,true,rate},pump,{}));assert(e.flowStamp()==1050000);assert(e.pressure({3,1060000,true},pump)&&e.flowStamp()==1050000);e.end();assert(!e.flowStamp());}
    unsigned cases=0;char json[1024];
    for(unsigned i=0;i<1000;++i){TelemetryCapture t;ShotTrace<4> trace;MachineInput in{};MachineView v{};v.mode=MachineMode::Brew;ShotEstimate e{};e.valid=true;e.flow=2;e.water=3;e.weight=1;const uint64_t start=10000000+i*10000000ULL;
        ShotSource source{0,i+1,7,0,true,true};auto a=t.capture(start,v,in,e,policy,true,0,false,source);assert(a.source.recipeId==i+1&&a.source.recipeRevision==7&&a.source.adaptive&&a.source.phaseKnown&&!a.source.flowStampUs);trace.consume(start,a);
        assert(telemetryJson(start,&a,json,sizeof json)&&std::string(json).find("\"estimator_stamp_us\":null")!=std::string::npos);source.flowStampUs=start+200000;source.phaseElapsedMs=200;
        a=t.capture(start+200000,v,in,e,policy,true,0,false,source);assert(a.source.flowStampUs==start+200000&&a.source.phaseElapsedMs==200);trace.consume(start+200000,a);
        assert(telemetryJson(start+200000,&a,json,sizeof json));const std::string full(json);assert(full.find("fallback_unqualified")!=std::string::npos&&full.find("\"calibration_revision\":null")!=std::string::npos);
        for(size_t cap:{size_t(1),full.size(),full.size()+1}){std::memset(json,0x5a,sizeof json);const bool ok=telemetryJson(start+200000,&a,json,cap);assert(ok==(cap>full.size())&&json[cap]==0x5a);if(ok)assert(std::string(json)==full);else assert(!json[0]);}
        source.recipeRevision=8;source.phaseElapsedMs=0;source.flowStampUs=start+400000;a=t.capture(start+400000,v,in,e,policy,true,1,false,source);assert(a.source.recipeRevision==7&&!a.source.phaseKnown&&!a.source.flowStampUs);trace.consume(start+400000,a);
        v.mode=MachineMode::ShotComplete;a=t.capture(start+600000,v,in,e,policy,true,1,false,source);assert(a.source.recipeRevision==7&&!a.source.phaseKnown&&!a.source.flowStampUs);trace.consume(start+600000,a);assert(trace.summary().recipeId==i+1&&trace.summary().recipeRevision==7&&trace.summary().adaptive);assert(traceSummaryJson(start+600000,trace.summary(),json,sizeof json)&&std::string(json).find("fallback_unqualified")!=std::string::npos);
        v.mode=MachineMode::Brew;source.recipeId=i+2;source.flowStampUs=start+600000;a=t.capture(start+800000,v,in,e,policy,true,0,false,source);assert(a.source.recipeRevision==8&&a.source.recipeId==i+2&&!a.source.flowStampUs);trace.consume(start+800000,a);assert(trace.summary().recipeRevision==8);
        a=t.capture(start+900000,v,in,e,policy,false,0,false,source);assert(!a.source.phaseKnown&&!a.source.flowStampUs&&a.source.recipeRevision==8);v.mode=MachineMode::Brew;a=t.capture(start+1000000,v,in,e,policy,true,255,true,source);assert(!a.source.recipeId&&!a.source.adaptive&&!a.source.phaseKnown&&!a.source.flowStampUs);++cases;
    }
    std::cout<<cases<<" immutable shot revision, rollover to new shot, fault, manual, exact-fit, fallback and missing estimator provenance cases passed; actual phase clock and estimator timestamps at four rates passed.\n";
}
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
int main(){decisions();sourceChecks();integrated();}
