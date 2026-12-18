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
inline void consumeAdaptivePublication(AdaptiveRuntimeObserver& observer,uint64_t now,const LiveTelemetry* snapshot,const AdaptiveObservationPublication* p,uint64_t maxAge){
    if(!p||!snapshot||!maxAge||p->publishedAt>now||now-p->publishedAt>maxAge||!p->qualification.matches(*snapshot)){
        observer.consume(now,snapshot);return;
    }
    const auto* evidence=p->hasEvidence&&p->evidence.stampUs<=p->publishedAt?&p->evidence:nullptr;
    observer.consume(now,snapshot,&p->qualification,evidence);
}
}
