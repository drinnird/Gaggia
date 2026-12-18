#pragma once
// This harness is deliberately virtual: all times below are synthetic event
// timestamps, no real line timer, GPIO, sensor, UART or pump backend exists.
#include "target/ShadowTransaction.h"
#include "target/LiveDisplay.h"
#include "target/TelemetryJson.h"
namespace gaggia::bench {
using namespace target;
constexpr uint64_t periodUs=5000;
constexpr unsigned stepsPerEpoch=2400; // 12 simulated seconds
struct Result {uint64_t digest=14695981039346656037ull,activations=0;uint32_t steps=0,modes=0,failures=0;};
// Reference traces from the verified WP54 ESP32 log, not host floating-point
// traces. The release remains synthetic; a match cannot qualify hardware.
inline bool deviceReference(unsigned rate,const Result& r){
    uint64_t digest=0,activations=0;
    switch(rate){case 50:digest=11155442736583509032ull;activations=158;break;
        case 60:digest=12743603061936010727ull;activations=189;break;
        case 100:digest=14514584984600066718ull;activations=156;break;
        case 120:digest=4323730875719974505ull;activations=189;break;
        default:return false;}
    return r.steps==stepsPerEpoch&&r.failures==0&&r.modes==318&&r.digest==digest&&r.activations==activations;
}
struct CycleEvidence {
    unsigned epochs=0,references=0,pairMatches=0,loadPairs=0,failures=0;
    uint32_t steps=0,maxExec=0,maxLate=0;
    bool add(uint32_t epoch,unsigned rate,bool loaded,bool complete,const Result& r,uint32_t skipped,uint32_t over,uint32_t missed,uint32_t exec,uint32_t late,bool pairMatch,bool loadObserved){
        const unsigned expectedRates[]={50,60,100,120};
        if(epochs>=8)return false;
        const bool sequence=epoch>0&&(epoch-1)%8==epochs&&rate==expectedRates[epochs/2]&&loaded==bool(epochs%2);
        if(!sequence||!complete||r.failures||skipped||over||missed)++failures;
        if(deviceReference(rate,r))++references;
        steps+=r.steps;maxExec=std::max(maxExec,exec);maxLate=std::max(maxLate,late);
        if(loaded){if(pairMatch)++pairMatches;if(loadObserved)++loadPairs;}
        return ++epochs==8;
    }
    bool passed()const{return epochs==8&&references==8&&pairMatches==4&&failures==0&&steps==8*stepsPerEpoch;}
};
inline void mix(uint64_t& h,uint64_t v){h^=v;h*=1099511628211ull;}
inline MachineSettings settings(unsigned rate){return {{1,170,-.2f,12,150000,30000,20000,20000,180000000},{rate==50||rate==100?50u:60u,.27f,-.2f,12},50000,120000,{12,12,100,200,180000},{93,140,11,2,3,100,2,4,true,true,200000},{3000000,8000000,1000000,85,4},50000};}
class Scenario {
public:
    Scenario(unsigned rate,bool adaptive):machine_(settings(rate)){
        if(!simulation::timingFor(rate,timing_)||!pump_.reset(0)){++result_.failures;return;}
        for(unsigned i=0;i<33;++i){now_+=timing_.nominalUs;pump_.edge(now_,[](uint64_t){return true;});}
        edge_=now_+timing_.nominalUs;
        Program p{};p.count=2;p.phases[0].meta.pressureMode=true;p.phases[0].meta.preinfusionFinished=true;p.phases[0].start=2;p.phases[0].end=9;p.phases[0].curve=Curve::Linear;p.phases[0].transitionMs=500;p.phases[0].stop.timeMs=1000;
        p.phases[1].end=2;p.phases[1].restriction=9;p.phases[1].stop.timeMs=1000;
        if(adaptive)p.adaptive={0,3,100,500,.8f,3.5f,.5f,1.f};
        if(!machine_.load(p))++result_.failures;
    }
    bool step(bool interfaceOnline,LiveTelemetry& out){
        if(result_.steps>=stepsPerEpoch||result_.failures)return false;
        const uint64_t next=now_+periodUs;unsigned events=0;
        while(std::min(edge_,alarm_)<=next){
            if(++events>8){++result_.failures;return false;}
            const auto at=std::min(edge_,alarm_);
            if(at==alarm_){pump_.expired(at);alarm_=UINT64_MAX;}
            if(at==edge_){pump_.edge(at,[](uint64_t){return true;});if(pump_.stats().pending)alarm_=at+timing_.gateUs;edge_+=timing_.nominalUs;}
        }
        now_=next;const unsigned ms=result_.steps*5;
        const bool brew=(ms>=500&&ms<3000)||(ms>=4000&&ms<5000)||(ms>=6000&&ms<7200)||(ms>=9500&&ms<11800);
        const bool steam=ms>=3500&&ms<5500;
        const bool bad=ms>=6500&&ms<6650;
        const float temp=steam?100.f:93.f;const float pressure=steam?1.f:3.f;
        const auto sel=switches_.sample(now_,brew,steam,false);
        MachineInput in{{temp,now_,true},{pressure,now_,!bad},sel,brew,steam,false,false,interfaceOnline,interfaceOnline};
        ShadowTransaction tx(now_,pump_.stats());machine_.tick(now_,in,tx,false);
        const bool committed=tx.commit(now_,20000,pump_);if(!committed)machine_.rejectCommit();
        out=capture_.captureMachine(now_,machine_,in,committed,1,1);
        const auto view=machine_.view();const auto d=control::atTime(view.grant,now_);const auto s=pump_.stats();
        if(!committed||s.fault!=ShadowFault::None||view.mode==MachineMode::Critical||(bad&&(d.pump!=0||d.heat||d.valve)))++result_.failures;
        result_.modes|=1u<<unsigned(view.mode);++result_.steps;result_.activations=s.activations;
        mix(result_.digest,unsigned(view.mode));mix(result_.digest,unsigned(view.fault));uint32_t pumpBits=0;std::memcpy(&pumpBits,&d.pump,sizeof pumpBits);mix(result_.digest,pumpBits);mix(result_.digest,view.grant.allowed);mix(result_.digest,view.grant.issued);mix(result_.digest,view.grant.expires);mix(result_.digest,d.heat);mix(result_.digest,d.valve);mix(result_.digest,machine_.phase());mix(result_.digest,s.activations);
        return !result_.failures;
    }
    Result result()const{return result_;}
private:
    MachineShadow machine_;ShadowPump pump_{};LocalInputs switches_{10000};TelemetryCapture capture_{};simulation::LineTiming timing_{};uint64_t now_=0,edge_=0,alarm_=UINT64_MAX;Result result_{};
};
// Service owns all formatting and history. The output sink counts/discards
// bytes, never accesses hardware. No qualification is supplied to observer.
struct ServiceResult {uint32_t frames=0,bytes=0,errors=0;};
class Service {
public:
    ServiceResult consume(const LiveTelemetry& s){
        ServiceResult r{};observer_.consume(s.captured,&s);trace_.consume(s.captured,s);
        for(uint8_t b:{uint8_t(0x66),uint8_t(9),uint8_t(255),uint8_t(255),uint8_t(255)})display_.byte(s.captured,b);
        display_.step(s.captured,&s,[&](const uint8_t*,size_t n){const size_t sent=std::min<size_t>(n,17);r.bytes+=sent;return sent;});
        auto report=observer_.report();if(telemetryJson(s.captured,&s,json_,sizeof json_,&report)){++r.frames;r.bytes+=std::strlen(json_);}else ++r.errors;
        return r;
    }
    const char* latestJson()const{return json_;}
private:
    LiveDisplay display_{};AdaptiveRuntimeObserver observer_{250000};ShotTrace<768> trace_{};char json_[2048]{};
};
}
