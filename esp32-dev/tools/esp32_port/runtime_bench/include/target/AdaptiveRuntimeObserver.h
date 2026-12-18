#pragma once
// Lower-priority read-only consumer of post-commit telemetry. No actuator,
// profile mutation, storage, HTTP or controller reference. Qualification is
// supplied by a future independent local adapter, never by a browser or the
// legacy predictive output detector alone. The SDK shadow supplies NONE.
#include "AdaptiveProfilePreview.h"
#include "LiveTelemetry.h"
namespace gaggia::target {
struct AdaptiveQualification {
    uint64_t shot=0;uint32_t recipeId=0,recipeRevision=0,calibrationRevision=0;
    bool qualified=false;
    bool matches(const LiveTelemetry& s)const{return qualified&&calibrationRevision&&shot==s.shotId&&recipeId&&recipeId==s.source.recipeId&&recipeRevision&&recipeRevision==s.source.recipeRevision;}
};
struct QualifiedFlowEvidence {
    AdaptiveQualification binding{};uint64_t stampUs=0;float correctedInflow=0;
    bool outputEstablished=false,calibratedDomain=false,bypassExcluded=false;
};
enum class AdaptiveRuntimeState:uint8_t {Idle,Unqualified,Learning,LearnedPreview,Fallback};
struct AdaptiveRuntimeReport {
    uint64_t shot=0;uint32_t recipeId=0,recipeRevision=0,calibrationRevision=0;
    AdaptiveRuntimeState state=AdaptiveRuntimeState::Idle;AdaptiveDecision decision{};uint64_t snapshotUs=0;
};
class AdaptiveRuntimeObserver {
public:
    explicit AdaptiveRuntimeObserver(uint64_t maxAgeUs):maxAge_(maxAgeUs){}
    AdaptiveRuntimeReport report()const{return report_;}
    void consume(uint64_t now,const LiveTelemetry* s,const AdaptiveQualification* q=nullptr,const QualifiedFlowEvidence* evidence=nullptr){
        // A missing/stale/faulted snapshot ends this observation, not the shot.
        // Do not re-arm the same shot on reconnection or an old publication.
        if(haveClock_&&now<lastNow_)clockFault_=true;
        if(clockFault_||!s||!s->committed||!displayFresh(now,*s)||!maxAge_||now-s->captured>maxAge_||!s->shotRunning||s->view.mode!=MachineMode::Brew||s->manual||!s->source.adaptive){
            retire();if(s&&s->shotId>highestShot_)highestShot_=s->shotId;lastNow_=now;haveClock_=true;return;
        }
        haveClock_=true;lastNow_=now;
        if(!s->shotId||s->shotId<highestShot_){retire();return;}
        const auto& plan=s->adaptiveFrame.plan;
        if(s->shotId>highestShot_){
            retire();highestShot_=s->shotId;
            report_={s->shotId,s->source.recipeId,s->source.recipeRevision,0,AdaptiveRuntimeState::Unqualified,{plan.fallback,plan.restriction,false}};
            plan_=plan;lastCaptured_=s->captured;lastStamp_=0;lastPhase_=s->phase;lastPhaseMs_=s->source.phaseElapsedMs;report_.snapshotUs=s->captured;
            if(!s->source.phaseKnown||!plan.valid()||s->phase>plan.spec.learning||!q||!q->matches(*s)||!learner_.beginPlan(plan,s->shotId,s->source.recipeRevision,q->calibrationRevision,maxAge_))return;
            report_.calibrationRevision=q->calibrationRevision;report_.state=AdaptiveRuntimeState::Learning;
        }
        if(report_.shot!=s->shotId||report_.state==AdaptiveRuntimeState::Idle)return;
        if(s->source.recipeId!=report_.recipeId||s->source.recipeRevision!=report_.recipeRevision||s->captured<lastCaptured_){retire();return;}
        report_.snapshotUs=s->captured;
        if(report_.state==AdaptiveRuntimeState::Unqualified||report_.state==AdaptiveRuntimeState::Fallback){lastCaptured_=s->captured;return;}
        if(!q||!q->matches(*s)||q->calibrationRevision!=report_.calibrationRevision||s->source.recipeId!=report_.recipeId||s->source.recipeRevision!=report_.recipeRevision||!s->source.phaseKnown||s->phase>=Program::Capacity||s->phase<lastPhase_||(s->phase==lastPhase_&&s->source.phaseElapsedMs<lastPhaseMs_)||!plan_.matches(plan)){
            fallback();return;
        }
        lastCaptured_=s->captured;lastPhase_=s->phase;lastPhaseMs_=s->source.phaseElapsedMs;
        if(s->phase>size_t(plan.spec.learning)+1){fallback();return;}
        if(report_.state==AdaptiveRuntimeState::LearnedPreview)return;
        const auto stamp=s->source.flowStampUs;
        if((lastStamp_&&!stamp)||(stamp&&stamp<lastStamp_)||(lastStamp_&&(!s->shotAvailable||!s->shot.valid))){fallback();return;}
        if(stamp&&stamp!=lastStamp_){
            lastStamp_=stamp;const auto& flow=s->adaptiveFrame.flow;
            if(flow.phase>=Program::Capacity||flow.phase>s->phase||(flow.phase==s->phase&&flow.elapsedMs>s->source.phaseElapsedMs)||(size_t(flow.phase)+1==s->phase&&flow.elapsedMs>s->adaptiveFrame.previousPhaseMs)){fallback();return;}
            // Never use current phase/current pressure for an older interval.
            // Reject any interval crossing a phase boundary or using held pressure.
            const bool qualified=evidence&&evidence->binding.matches(*s)&&evidence->binding.calibrationRevision==q->calibrationRevision&&evidence->stampUs==stamp;
            if(flow.phase==plan.spec.learning){
                learner_.observe({s->shotId,stamp,now,s->source.recipeRevision,q->calibrationRevision,flow.elapsedMs,flow.phase,flow.pressure,qualified?evidence->correctedInflow:0.f,
                    qualified&&flow.wholePhase&&!flow.held&&s->shotAvailable&&s->shot.valid&&stamp<=s->captured,
                    qualified&&evidence->outputEstablished&&s->shot.output,qualified&&evidence->calibratedDomain,qualified&&evidence->bypassExcluded});
            }
        }
        if(s->phase==size_t(plan.spec.learning)+1){
            if(uint64_t(s->source.phaseElapsedMs)*1000>maxAge_){fallback();return;}
            const auto d=learner_.capture(s->shotId,s->source.recipeRevision,q->calibrationRevision,s->phase,s->adaptiveFrame.previousPhaseMs,now);
            if(!d.learned){fallback();return;}
            report_.state=AdaptiveRuntimeState::LearnedPreview;report_.decision=d;
        }
    }
private:
    void retire(){learner_.reset();plan_={};report_={};lastCaptured_=lastStamp_=0;lastPhase_=0;lastPhaseMs_=0;}
    void fallback(){learner_.reset();report_.state=AdaptiveRuntimeState::Fallback;report_.decision={plan_.fallback,plan_.restriction,false};}
    const uint64_t maxAge_;uint64_t highestShot_=0,lastNow_=0,lastCaptured_=0,lastStamp_=0;uint32_t lastPhaseMs_=0;uint8_t lastPhase_=0;bool haveClock_=false,clockFault_=false;
    AdaptiveRunPlan plan_{};AdaptiveProfilePreview learner_{};AdaptiveRuntimeReport report_{};
};
}
