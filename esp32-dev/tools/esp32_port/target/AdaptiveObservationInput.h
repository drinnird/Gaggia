#pragma once
// Value-only local evidence publication for the advisory observer. The
// producer must independently establish the qualification and calibrated
// flow domain. This adapter does not infer qualification from telemetry,
// a factory model, a web request, or unloaded pump calibration.
#include "AdaptiveRuntimeObserver.h"
namespace gaggia::target {
struct AdaptiveObservationPublication {
    AdaptiveQualification qualification{};
    QualifiedFlowEvidence evidence{};
    uint64_t publishedAt=0;
    bool hasEvidence=false;
};
static_assert(std::is_trivially_copyable<AdaptiveObservationPublication>::value,"Evidence mailbox requires a value type");
inline ShadowAdaptiveInput shadowAdaptiveInput(uint64_t now,const LiveTelemetry& last,const AdaptiveObservationPublication* publication,const AdaptiveRuntimeReport* report){
    if(!publication||!report||!last.committed||!last.shotRunning||last.manual||!last.source.adaptive||!last.source.phaseKnown||last.view.pressureHeld||last.captured>now||now-last.captured>250000||publication->publishedAt>now||now-publication->publishedAt>250000||!publication->qualification.matches(last)||report->state!=AdaptiveRuntimeState::LearnedPreview||!report->decision.learned||report->shot!=last.shotId||report->recipeId!=last.source.recipeId||report->recipeRevision!=last.source.recipeRevision||report->calibrationRevision!=publication->qualification.calibrationRevision||report->snapshotUs>last.captured||now-report->snapshotUs>250000||report->decision.pressureRestriction!=last.adaptiveFrame.plan.restriction)return {};
    return {last.shotId,report->snapshotUs,report->recipeId,report->recipeRevision,report->calibrationRevision,report->decision.target,true};
}
inline void consumeAdaptivePublication(AdaptiveRuntimeObserver& observer,uint64_t now,const LiveTelemetry* snapshot,const AdaptiveObservationPublication* p,uint64_t maxAge){
    if(!p||!snapshot||!maxAge||p->publishedAt>now||now-p->publishedAt>maxAge||!p->qualification.matches(*snapshot)){
        observer.consume(now,snapshot);return;
    }
    const auto* evidence=p->hasEvidence&&p->evidence.stampUs<=p->publishedAt?&p->evidence:nullptr;
    observer.consume(now,snapshot,&p->qualification,evidence);
}
}
