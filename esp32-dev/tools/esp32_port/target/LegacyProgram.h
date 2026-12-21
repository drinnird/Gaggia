#pragma once
#include "BrewControl.h"
#include <array>
#include <optional>
namespace gaggia::target {
// Native trusted recipe representation only. No Gen3 import or dynamic memory.
// Bounds supplied by machine configuration; these are not hardware limits.
enum class Curve : uint8_t { EaseInOut, EaseIn, EaseOut, Linear, Instant };
struct PhaseLimits { float pressure,flow,weight,water;uint32_t timeMs; float temperatureMin=0,temperatureMax=0; };
struct PhaseStops {int32_t timeMs=-1;float pressureAbove=-1,pressureBelow=-1,flowAbove=-1,flowBelow=-1,weight=-1,water=-1;};
struct PhaseSpec {PredictivePhase meta{};float start=-1,end=0,restriction=-1;Curve curve=Curve::Instant;uint32_t transitionMs=0;PhaseStops stop{};float temperatureC=-1;};
struct GlobalStops {int32_t timeMs=-1;float weight=-1,water=-1;};
// Optional v3 observation policy. One adjacent pressure/flow pair per recipe.
// Conventional flow phase remains the executable fallback.
struct AdaptiveSpec {
    uint8_t learning=255,minSamples=0;uint16_t spacingMs=0;uint32_t windowMs=0;
    float minFlow=0,maxFlow=0,maxSpread=0,slewPerSecond=0;
    bool enabled()const{return learning!=255;}
    bool empty()const{return !enabled()&&!minSamples&&!spacingMs&&!windowMs&&minFlow==0&&maxFlow==0&&maxSpread==0&&slewPerSecond==0;}
};
struct Program {static constexpr size_t Capacity=16;std::array<PhaseSpec,Capacity> phases{};size_t count=0;GlobalStops stop{};float temperatureC=-1;AdaptiveSpec adaptive{};};
// -1 inherits; zero never represents a temperature. Old callers opt out of
// overrides by leaving both reviewed temperature bounds at zero.
inline bool temperatureOverrideValid(float t,const PhaseLimits& l){
    return t==-1||(std::isfinite(t)&&std::isfinite(l.temperatureMin)&&std::isfinite(l.temperatureMax)&&l.temperatureMin>10&&l.temperatureMax>=l.temperatureMin&&t>=l.temperatureMin&&t<=l.temperatureMax);
}
inline bool hasTemperatureOverrides(const Program& p){
    if(p.temperatureC!=-1)return true;
    for(size_t i=0;i<p.count&&i<p.Capacity;++i)if(p.phases[i].temperatureC!=-1)return true;
    return false;
}
inline bool adaptiveValid(const Program& p,const PhaseLimits& l){
    const auto& a=p.adaptive;if(!a.enabled())return a.empty();
    if(p.count>Program::Capacity||size_t(a.learning)+1>=p.count||a.minSamples<3||a.minSamples>16||!a.spacingMs||!a.windowMs||a.windowMs>l.timeMs||uint64_t(a.spacingMs)*(a.minSamples-1)>a.windowMs||
       !std::isfinite(a.minFlow)||!std::isfinite(a.maxFlow)||!std::isfinite(a.maxSpread)||!std::isfinite(a.slewPerSecond)||a.minFlow<=0||a.maxFlow<a.minFlow||a.maxFlow>l.flow||a.maxSpread<=0||a.maxSpread>l.flow||a.slewPerSecond<=0||a.slewPerSecond>l.flow)return false;
    const auto& learn=p.phases[a.learning];const auto& flow=p.phases[a.learning+1];
    return learn.meta.pressureMode&&learn.meta.preinfusionFinished&&!learn.meta.soakEnabled&&learn.end>0&&learn.stop.timeMs>0&&a.windowMs<=uint32_t(learn.stop.timeMs)&&learn.transitionMs<=uint32_t(learn.stop.timeMs)-a.windowMs&&
           !flow.meta.pressureMode&&flow.end>=a.minFlow&&flow.end<=a.maxFlow&&flow.restriction>0&&flow.restriction<=l.pressure;
}
// Immutable compact observation descriptor. No pointer to the selected program
// crosses cores. A full recipe is validated before controller selection.
struct AdaptiveRunPlan {
    AdaptiveSpec spec{};uint32_t durationMs=0;
    float fallback=0,restriction=0,learningPressure=0,pressureLimit=0,flowLimit=0;
    static AdaptiveRunPlan fromSelected(const Program& p,const PhaseLimits& l){
        if(!p.adaptive.enabled()||p.count>Program::Capacity||size_t(p.adaptive.learning)+1>=p.count)return {};
        const auto& learn=p.phases[p.adaptive.learning];const auto& next=p.phases[p.adaptive.learning+1];
        if(learn.stop.timeMs<=0)return {};
        return {p.adaptive,uint32_t(learn.stop.timeMs),next.end,next.restriction,learn.end,l.pressure,l.flow};
    }
    bool valid()const{
        const auto& a=spec;
        return a.enabled()&&size_t(a.learning)+1<Program::Capacity&&durationMs&&a.windowMs&&a.windowMs<=durationMs&&a.spacingMs&&a.minSamples>=3&&a.minSamples<=16&&uint64_t(a.spacingMs)*(a.minSamples-1)<=a.windowMs&&
            std::isfinite(pressureLimit)&&pressureLimit>0&&std::isfinite(flowLimit)&&flowLimit>0&&std::isfinite(learningPressure)&&learningPressure>0&&learningPressure<=pressureLimit&&std::isfinite(restriction)&&restriction>0&&restriction<=pressureLimit&&
            std::isfinite(a.minFlow)&&std::isfinite(a.maxFlow)&&a.minFlow>0&&a.maxFlow>=a.minFlow&&a.maxFlow<=flowLimit&&std::isfinite(fallback)&&fallback>=a.minFlow&&fallback<=a.maxFlow&&std::isfinite(a.maxSpread)&&a.maxSpread>0&&a.maxSpread<=flowLimit&&std::isfinite(a.slewPerSecond)&&a.slewPerSecond>0&&a.slewPerSecond<=flowLimit;
    }
    bool matches(const AdaptiveRunPlan& b)const{
        const auto& a=spec;const auto& c=b.spec;
        return a.learning==c.learning&&a.minSamples==c.minSamples&&a.spacingMs==c.spacingMs&&a.windowMs==c.windowMs&&a.minFlow==c.minFlow&&a.maxFlow==c.maxFlow&&a.maxSpread==c.maxSpread&&a.slewPerSecond==c.slewPerSecond&&durationMs==b.durationMs&&fallback==b.fallback&&restriction==b.restriction&&learningPressure==b.learningPressure&&pressureLimit==b.pressureLimit&&flowLimit==b.flowLimit;
    }
};
// Internal shadow-only execution input. The controller-side adapter must bind
// this to its own committed shot and an independent local evidence publication.
// No HTTP, UART, storage or physical output code may construct this input.
struct ShadowAdaptiveInput {uint64_t shot=0,observedAt=0;uint32_t recipe=0,revision=0,calibration=0;float target=0;bool qualified=false;};
class ShadowAdaptiveTarget {
public:
    void reset(){*this=ShadowAdaptiveTarget{};}
    bool apply(const AdaptiveRunPlan& plan,size_t phase,uint32_t phaseMs,uint32_t previousMs,uint64_t now,const ShadowAdaptiveInput* evidence,bool held,BrewCommand& command){
        if(!plan.valid()||phase!=size_t(plan.spec.learning)+1||command.phase.pressureMode||command.restriction!=plan.restriction)return false;
        if(disarmed_)return false;
        const bool valid=!held&&evidence&&evidence->qualified&&evidence->shot&&evidence->recipe&&evidence->revision&&evidence->calibration&&evidence->observedAt<=now&&now-evidence->observedAt<=250000&&std::isfinite(evidence->target)&&evidence->target>=plan.spec.minFlow&&evidence->target<=plan.spec.maxFlow&&previousMs>=plan.durationMs&&previousMs-plan.durationMs<=250;
        if(!valid){if(active_||phaseMs>250)disarmed_=true;return false;}
        if(!active_){if(phaseMs>250||!std::isfinite(command.target)||command.target<0||command.target>plan.flowLimit){disarmed_=true;return false;}
            binding_=*evidence;initial_=command.target;started_=now;active_=true;}
        else if(now<started_||evidence->shot!=binding_.shot||evidence->recipe!=binding_.recipe||evidence->revision!=binding_.revision||evidence->calibration!=binding_.calibration||evidence->target!=binding_.target){disarmed_=true;return false;}
        const float span=plan.spec.slewPerSecond*(float(now-started_)/1000000.f);
        const float delta=binding_.target-initial_;
        command.target=initial_+std::fmax(-span,std::fmin(span,delta));return true;
    }
private:
    ShadowAdaptiveInput binding_{};uint64_t started_=0;float initial_=0;bool active_=false,disarmed_=false;
};
struct ProgramSample {float pressure=0,flow=0,weight=0,water=0;};
enum class ProgramState {Idle, Running, Finished, Fault};
class LegacyProgram {
public:
    explicit LegacyProgram(PhaseLimits l):limits_(l){}
    bool load(const Program& p,uint32_t prefillDeadlineMs=0){
        if(state_==ProgramState::Running)return false;
        if(!validate(p,limits_)||prefillDeadlineMs>limits_.timeMs)return false;
        program_=p;prefillDeadlineMs_=prefillDeadlineMs;
        // Original addSoakPhase emits pressure=-1, restriction=-1 for a
        // no-maintenance soak. Canonicalize this specific trusted sentinel
        // to explicit zero demand, not an arbitrary negative ramp.
        for(size_t i=0;i<program_.count;++i)if(noMaintenanceSoak(program_.phases[i]))program_.phases[i].end=0;
        loaded_=true;resetRuntime();return true;
    }
    bool begin(uint64_t now){
        if(!loaded_||state_==ProgramState::Running)return false;
        start_=last_=now;phaseStart_=previousPhaseElapsed_=0;index_=0;snapshot_={};lastSample_={};state_=ProgramState::Running;return true;
    }
    void end(){if(state_==ProgramState::Running)state_=ProgramState::Finished;}
    ProgramState state()const{return state_;}
    size_t index()const{return index_;}
    uint32_t elapsedMs()const{return elapsedAt(last_);}
    uint32_t elapsedAt(uint64_t now)const{return state_==ProgramState::Running&&now>=last_&&now-start_<=uint64_t(limits_.timeMs)*1000?uint32_t((now-start_)/1000)-phaseStart_:0;}
    uint32_t previousPhaseElapsedMs()const{return state_==ProgramState::Running?previousPhaseElapsed_:0;}
    // Controller-owner only. Retain the already validated/canonicalized recipe
    // across recovery, but reconstruct all mutable execution state.
    void resetRuntime(){state_=ProgramState::Idle;index_=0;start_=last_=0;phaseStart_=previousPhaseElapsed_=0;snapshot_={};lastSample_={};}
    const Program& selectedProgram()const{return program_;}
    // One bounded loop; instant phases use the same snapshot/time, as legacy.
    ProgramState step(uint64_t now,ProgramSample s,BrewCommand& out){
        out={};if(state_!=ProgramState::Running)return state_;
        if(now<last_||!sampleValid(s)||now-start_>uint64_t(limits_.timeMs)*1000){state_=ProgramState::Fault;return state_;}
        last_=now;lastSample_=s;const uint32_t elapsed=static_cast<uint32_t>((now-start_)/1000);
        if(globalReached(elapsed,s)){state_=ProgramState::Finished;return state_;}
        while(index_<program_.count){
            const auto& p=program_.phases[index_];const uint32_t phaseMs=elapsed-phaseStart_;
            // A failed prefill never falls through to the high-pressure stages.
            if(index_==0&&prefillDeadlineMs_&&phaseMs>=prefillDeadlineMs_&&!reached(p.stop,phaseMs,s)){state_=ProgramState::Fault;return state_;}
            if(!reached(p.stop,phaseMs,s)){
                const float initial=p.start>0?p.start:(p.meta.pressureMode?snapshot_.pressure:snapshot_.flow);
                float target=transition(p,phaseMs,initial);
                if(!std::isfinite(target)||target<0||target>(p.meta.pressureMode?limits_.pressure:limits_.flow)){state_=ProgramState::Fault;return state_;}
                out={p.meta,target,std::fmax(0.f,p.restriction),0};return state_;
            }
            snapshot_=s;previousPhaseElapsed_=phaseMs;phaseStart_=elapsed;++index_;
        }
        state_=ProgramState::Finished;return state_;
    }
private:
    static bool positive(float x){return std::isfinite(x)&&x>0;}
    static bool field(float x,float limit){return std::isfinite(x)&&(x==-1||(x>=0&&x<=limit));}
    static bool duration(int32_t t,const PhaseLimits& limits){return t==-1||(t>=0&&uint32_t(t)<=limits.timeMs);}
    static bool noMaintenanceSoak(const PhaseSpec& x){return x.meta.pressureMode&&x.start==-1&&x.end==-1&&x.restriction==-1&&x.transitionMs==0&&x.curve==Curve::Instant;}
public:
    // Pure validation: no program copy, canonicalization or controller state.
    static bool validate(const Program& p,const PhaseLimits& limits){
        if(!positive(limits.pressure)||!positive(limits.flow)||!positive(limits.weight)||!positive(limits.water)||!limits.timeMs||!temperatureOverrideValid(p.temperatureC,limits)||!p.count||p.count>Program::Capacity||!duration(p.stop.timeMs,limits)||!field(p.stop.weight,limits.weight)||!field(p.stop.water,limits.water))return false;
        for(size_t i=0;i<p.count;++i){const auto& x=p.phases[i];const auto& s=x.stop;
            const float bound=x.meta.pressureMode?limits.pressure:limits.flow;
            if(!temperatureOverrideValid(x.temperatureC,limits)||!x.meta.valid()||x.meta.preinfusionTarget>limits.pressure||x.meta.multiFlowStart>limits.pressure||x.meta.transitionFlowStart>limits.pressure||!field(x.start,bound)||!field(x.end,bound)||(x.end<0&&!noMaintenanceSoak(x))||!field(x.restriction,x.meta.pressureMode?limits.flow:limits.pressure)||unsigned(x.curve)>unsigned(Curve::Instant)||x.transitionMs>limits.timeMs||!duration(s.timeMs,limits)||!field(s.pressureAbove,limits.pressure)||!field(s.pressureBelow,limits.pressure)||!field(s.flowAbove,limits.flow)||!field(s.flowBelow,limits.flow)||!field(s.weight,limits.weight)||!field(s.water,limits.water))return false;
        }return adaptiveValid(p,limits);
    }
private:
    bool sampleValid(ProgramSample s)const{return std::isfinite(s.pressure)&&std::isfinite(s.flow)&&s.flow>=0&&std::isfinite(s.weight)&&s.weight>=lastSample_.weight&&std::isfinite(s.water)&&s.water>=lastSample_.water;}
    bool globalReached(uint32_t t,ProgramSample s)const{
        const auto& g=program_.stop;if(t<1000)return false;
        // Deliberate safety correction: an already exceeded weight stops even
        // when flow is zero. Otherwise preserve legacy half-second lookahead.
        const bool weight=g.weight>0&&(s.weight>=g.weight||(s.flow>0&&(g.weight-s.weight)/s.flow<.5f));
        return weight||(g.water>0&&s.water>g.water)||(g.timeMs>0&&t>=uint32_t(g.timeMs));
    }
    bool reached(const PhaseStops& x,uint32_t t,ProgramSample s)const{return (x.timeMs>=0&&t>=uint32_t(x.timeMs))||(x.weight>0&&s.weight>x.weight)||(x.pressureAbove>0&&s.pressure>x.pressureAbove)||(x.pressureBelow>0&&s.pressure<x.pressureBelow)||(x.flowAbove>0&&s.flow>x.flowAbove)||(x.flowBelow>0&&s.flow<x.flowBelow)||(x.water>0&&s.water-snapshot_.water>=x.water);}
    static float transition(const PhaseSpec& p,uint32_t t,float initial){
        if(!p.transitionMs)return p.end;
        float f=std::fmin(1.f,static_cast<float>(t)/static_cast<float>(p.transitionMs));
        switch(p.curve){case Curve::EaseIn:f=std::pow(f,1.675f);break;case Curve::EaseOut:f=1.f-std::pow(1.f-f,1.675f);break;case Curve::EaseInOut:f=.5f*(std::sin((f-.5f)*3.14159265358979323846f)+1.f);break;case Curve::Instant:f=1;break;case Curve::Linear:break;}
        return std::round((initial+(p.end-initial)*f)*10.f)/10.f;
    }
    const PhaseLimits limits_;Program program_{};ProgramState state_=ProgramState::Idle;bool loaded_=false;size_t index_=0;uint64_t start_=0,last_=0;uint32_t phaseStart_=0,previousPhaseElapsed_=0,prefillDeadlineMs_=0;ProgramSample snapshot_{},lastSample_{};
};
// Selects the phase after the current estimator update. Flow since the last
// update belongs to the previous phase; the next command uses the new phase.
// Provenance of the last *new* flow calculation, before phase advancement.
// A sample computed on a transition release still belongs to the old phase.
struct FlowPhaseSource {uint32_t elapsedMs=0;float pressure=0;uint8_t phase=255;bool wholePhase=false,held=false;};
class ProfileBrew {
public:
    ProfileBrew(control::Policy p,PumpCalibration c,uint64_t period,uint64_t maxInterval,PhaseLimits limits):brew_(std::in_place,p,c,period,maxInterval),program_(limits),limits_(limits){}
    bool load(const Program& p,uint32_t prefillDeadlineMs=0){return (brew_->state()==SessionState::WaitRelease||brew_->state()==SessionState::Ready)&&program_.load(p,prefillDeadlineMs);}
    void recover(control::Policy p,PumpCalibration c,uint64_t period,uint64_t maxInterval){brew_.emplace(p,c,period,maxInterval);program_.resetRuntime();command_={};flowPhase_={};intervalHeld_=false;adaptiveTarget_.reset();}
    bool installDeliveryCurve(const PumpDeliveryCurve& curve){return brew_->installDeliveryCurve(curve);}
    const Program& selectedProgram()const{return program_.selectedProgram();}
    uint32_t previousPhaseElapsedMs()const{return program_.previousPhaseElapsedMs();}
    FlowPhaseSource flowPhase()const{return flowPhase_;}
    template<class Pump> void tick(uint64_t now,SessionInput in,Pump& backend,bool machinePressureHeld=false,const ShadowAdaptiveInput* adaptiveInput=nullptr){
        if(brew_->state()==SessionState::Ready&&in.selection==Selection::Brew&&!in.rawReleased&&!in.stop&&!in.completed){
            flowPhase_={};intervalHeld_=false;adaptiveTarget_.reset();
            if(!program_.begin(now))in.inputFault=true;
            else {const auto s=program_.step(now,{},command_);if(s==ProgramState::Fault)in.inputFault=true;else if(s==ProgramState::Finished)in.completed=true;}
        }
        brew_->tickWith(now,in,command_,backend,[&](const ShotEstimate& e,BrewCommand& next,bool& completed){
            // The estimator ran before this callback using the previous command.
            // Record provenance only for a fresh flow interval of an adaptive recipe.
            if(program_.selectedProgram().adaptive.enabled()){
                const bool held=machinePressureHeld||brew_->pressureHeld();
                intervalHeld_|=held;
                if(now&&brew_->flowStamp()==now){
                    const auto phase=static_cast<uint8_t>(program_.index());
                    flowPhase_={program_.elapsedAt(now),e.pressure,phase,flowPhase_.phase==phase,intervalHeld_};
                    // A held endpoint also makes the next interval suspect.
                    intervalHeld_=held;
                }
            }
            const auto s=program_.step(now,{e.pressure,e.flow,e.weight,e.water},next);
            completed=s==ProgramState::Finished;
            if(s==ProgramState::Running&&program_.selectedProgram().adaptive.enabled()){
                // Only the learned flow phase changes; all normal pressure
                // limiting, stop conditions, leases and session guards remain.
                const auto plan=AdaptiveRunPlan::fromSelected(program_.selectedProgram(),limits_);
                adaptiveTarget_.apply(plan,program_.index(),program_.elapsedMs(),program_.previousPhaseElapsedMs(),now,adaptiveInput,machinePressureHeld||brew_->pressureHeld(),next);
            }
            return s==ProgramState::Running||completed;
        });
        if(brew_->state()!=SessionState::Running)program_.end();
    }
    template<class Pump> void tickManual(uint64_t now,SessionInput in,const BrewCommand& command,Pump& backend){program_.end();brew_->tick(now,in,command,backend);}
    bool armStop(AutoStopMode mode,uint32_t value,AutoStopLimits limits){return brew_->armStop(mode,value,limits);}
    AutoStopMode armedStopMode()const{return brew_->armedStopMode();}
    uint32_t armedStopValue()const{return brew_->armedStopValue();}
    control::Grant grant()const{return brew_->grant();}
    template<class Pump> void abort(uint64_t now,Pump& backend){brew_->abort(now,backend);program_.end();}
    bool pressureHeld()const{return brew_->pressureHeld();}
    uint64_t maxPlanningUs()const{return brew_->maxPlanningUs();}
    uint32_t phaseElapsedMs()const{return program_.elapsedMs();}
    uint64_t flowStamp()const{return brew_->flowStamp();}
    float shadowTarget()const{return command_.target;} // controller-owner diagnostic only
    float shadowRestriction()const{return command_.restriction;}
    SessionState state()const{return brew_->state();}size_t phase()const{return program_.index();}ShotEstimate estimate()const{return brew_->estimate();}ShotEstimate completedEstimate()const{return brew_->completedEstimate();}control::Demand demand(uint64_t now)const{return brew_->demand(now);}
private:std::optional<BrewControl> brew_;LegacyProgram program_;BrewCommand command_{};FlowPhaseSource flowPhase_{};bool intervalHeld_=false;PhaseLimits limits_;ShadowAdaptiveTarget adaptiveTarget_{};
};
}
