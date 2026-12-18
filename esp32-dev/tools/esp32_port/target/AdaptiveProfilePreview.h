#pragma once
// Observation-only. The selected Program's conventional phases remain the
// sole executable recipe. Trusted shadow producer supplies quality evidence;
// no inference from pressure alone, no actuator call, allocation or lock.
#include "LegacyProgram.h"
namespace gaggia::target {
struct AdaptiveObservation {
    uint64_t shot=0,stampUs=0,nowUs=0;uint32_t recipeRevision=0,calibrationRevision=0,phaseMs=0;
    size_t phase=0;float pressure=0,estimatedInflow=0;
    bool fresh=false,outputEstablished=false,calibratedDomain=false,bypassExcluded=false;
};
struct AdaptiveDecision {float target=0,pressureRestriction=0;bool learned=false;};
class AdaptiveProfilePreview {
public:
    bool begin(const Program& p,const PhaseLimits& l,uint64_t shot,uint32_t recipe,uint32_t calibration,uint64_t maxAgeUs){
        if(!LegacyProgram::validate(p,l)){reset();return false;}
        return beginPlan(AdaptiveRunPlan::fromSelected(p,l),shot,recipe,calibration,maxAgeUs);
    }
    // Service-side entry for the controller's immutable selected descriptor.
    bool beginPlan(const AdaptiveRunPlan& p,uint64_t shot,uint32_t recipe,uint32_t calibration,uint64_t maxAgeUs){
        reset();if(!shot||!recipe||!calibration||!maxAgeUs||!p.valid())return false;
        spec_=p.spec;shot_=shot;recipe_=recipe;calibration_=calibration;maxAge_=maxAgeUs;duration_=p.durationMs;
        fallback_=p.fallback;restriction_=p.restriction;learnPressure_=p.learningPressure;pressureLimit_=p.pressureLimit;flowLimit_=p.flowLimit;active_=true;return true;
    }
    // Samples only from the final stable window, never preinfusion/soak.
    // Retain at most the last 16 eligible, distinct samples. Invalid evidence
    // breaks continuity. No sorting or model fitting on each sample.
    bool observe(const AdaptiveObservation& s){
        if(!active_||captured_)return false;
        if(s.shot!=shot_||s.recipeRevision!=recipe_||s.calibrationRevision!=calibration_||s.nowUs<lastNow_){reset();return false;}
        lastNow_=s.nowUs;
        if(s.phase>=Program::Capacity||s.phase<lastPhase_){reset();return false;}
        lastPhase_=static_cast<uint8_t>(s.phase);
        if(s.phase==spec_.learning&&s.phaseMs<lastPhaseMs_){reset();return false;}
        if(s.phase==spec_.learning)lastPhaseMs_=s.phaseMs;
        if(s.phase!=spec_.learning||s.phaseMs<duration_-spec_.windowMs||s.phaseMs>duration_){if(s.phase>spec_.learning)clear();return false;}
        if(!s.fresh||!s.outputEstablished||!s.calibratedDomain||!s.bypassExcluded||s.stampUs>s.nowUs||s.nowUs-s.stampUs>maxAge_||!std::isfinite(s.pressure)||s.pressure<learnPressure_*.9f||s.pressure>pressureLimit_||!std::isfinite(s.estimatedInflow)||s.estimatedInflow<=0||s.estimatedInflow>flowLimit_){clear();return false;}
        if(s.stampUs<=seenStamp_)return false;
        seenStamp_=s.stampUs;
        if(count_&&s.stampUs-lastStamp_<uint64_t(spec_.spacingMs)*1000)return false;
        if(count_&&s.stampUs-lastStamp_>uint64_t(spec_.spacingMs)*2000)clear();
        samples_[next_]=s.estimatedInflow;next_=(next_+1)%samples_.size();if(count_<samples_.size())++count_;
        lastStamp_=s.stampUs;return true;
    }
    // One shot-local capture, only on the direct next phase at the timed
    // boundary. Early stops and skipped phases use the conventional fallback.
    AdaptiveDecision capture(uint64_t shot,uint32_t recipe,uint32_t calibration,size_t phase,uint32_t learningElapsedMs,uint64_t now){
        if(!active_||shot!=shot_||recipe!=recipe_||calibration!=calibration_||now<lastNow_){reset();return {};}
        lastNow_=now;
        // A frozen decision is scoped to its transition; no learned target
        // may be reused as the result for another phase or replayed boundary.
        if(captured_)return phase==size_t(spec_.learning)+1&&learningElapsedMs==capturedElapsed_?decision_:AdaptiveDecision{fallback_,restriction_,false};
        capturedElapsed_=learningElapsedMs;captured_=true;decision_={fallback_,restriction_,false};
        if(phase!=size_t(spec_.learning)+1||learningElapsedMs<duration_||uint64_t(learningElapsedMs-duration_)*1000>maxAge_||count_<spec_.minSamples||learningElapsedMs<lastPhaseMs_||uint64_t(learningElapsedMs-lastPhaseMs_)*1000>maxAge_||now<lastStamp_||now-lastStamp_>maxAge_)return decision_;
        // Adjacent accepted timestamps are spaced by at least spacingMs;
        // count >= minSamples proves the minimum span, including a full ring.
        // No fabricated oldest timestamp or extra timestamp buffer needed.
        // Insertion sort <=16 floats, exactly once at capture (shadow/service).
        for(size_t i=1;i<count_;++i){float x=samples_[i];size_t j=i;while(j&&samples_[j-1]>x){samples_[j]=samples_[j-1];--j;}samples_[j]=x;}
        const float mid=count_%2?samples_[count_/2]:(samples_[count_/2-1]+samples_[count_/2])*.5f;
        if(samples_[count_-1]-samples_[0]>spec_.maxSpread||mid<spec_.minFlow||mid>spec_.maxFlow)return decision_;
        decision_={mid,restriction_,true};return decision_;
    }
    // Hypothetical slew from a validated conventional initial flow; cannot
    // issue a pump command or change the independent pressure limiter.
    AdaptiveDecision previewAt(float initial,uint32_t elapsedMs)const{
        if(!captured_||!active_)return {};
        if(!decision_.learned||!std::isfinite(initial)||initial<0||initial>flowLimit_)return {fallback_,restriction_,false};
        const float step=spec_.slewPerSecond*(float(elapsedMs)/1000.f);
        const float delta=decision_.target-initial;
        return {initial+std::fmax(-step,std::fmin(step,delta)),restriction_,true};
    }
    void reset(){*this=AdaptiveProfilePreview{};}
private:
    void clear(){count_=next_=0;lastStamp_=0;}
    AdaptiveSpec spec_{};std::array<float,16> samples_{};uint8_t count_=0,next_=0;uint64_t shot_=0,maxAge_=0,lastNow_=0,lastStamp_=0,seenStamp_=0;
    uint32_t recipe_=0,calibration_=0,duration_=0,lastPhaseMs_=0,capturedElapsed_=0;uint8_t lastPhase_=0;float fallback_=0,restriction_=0,learnPressure_=0,pressureLimit_=0,flowLimit_=0;bool active_=false,captured_=false;AdaptiveDecision decision_{};
};
}
