#include "TelemetryJson.h"
#include <cassert>
#include <cstring>
#include <iostream>
#include <limits>
#include <random>
#include <string>
using namespace gaggia::target;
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
int main(){sourceChecks();}
