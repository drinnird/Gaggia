#pragma once
// Shadow-only SPSC bridge. Service cannot start, authorize, tick or resume a
// stage. No locks, allocation, formatting, or evidence fitting in controller.
#include "PumpWizardSequence.h"
#include <atomic>
namespace gaggia::target::wizard {
enum class ReceiptKind:uint8_t {Fit,Prediction,Measurement,Review};
struct ServiceReceipt {uint64_t session=0,ticket=0,planId=0;uint32_t revision=0;ReceiptKind kind{};bool accepted=false;};
// Both slots have exactly one producer and consumer, on different owners.
// A busy snapshot is dropped, never overwritten. No blocking or retry loop.
template<class T> class WizardSlot {
public:
    bool publish(const T& v){if(full_.load(std::memory_order_acquire))return false;value_=v;full_.store(1,std::memory_order_release);return true;}
    bool take(T& v){if(!full_.load(std::memory_order_acquire))return false;v=value_;full_.store(0,std::memory_order_release);return true;}
private:
    static_assert(std::atomic<uint32_t>::is_always_lock_free,"Require lock-free wizard handoff");
    std::atomic<uint32_t> full_{0};T value_{};
};
class WizardServiceMailbox {
public:
    bool publishSnapshot(const PumpWizardSequence& s){return snapshots_.publish(s.snapshot());} // controller
    bool takeSnapshot(SequenceSnapshot& s){return snapshots_.take(s);} // service
    // Trusted service verdict ONLY, never constructed by an HTTP parser.
    bool submit(const ServiceReceipt& r){return r.session&&r.ticket&&receipts_.publish(r);}
    // The controller invokes this independently of tick, even when no UI is
    // present. Stale or duplicate verdicts are discarded, never retried.
    bool consume(PumpWizardSequence& s,uint64_t now,const LocalGuards& guards){
        ServiceReceipt r{};if(!receipts_.take(r))return false;
        switch(r.kind){
        case ReceiptKind::Fit:if(r.planId||!r.revision)return false;return s.fitReceipt(r.session,r.ticket,r.revision,r.accepted,now,guards);
        case ReceiptKind::Prediction:return s.predictionReceipt(r.session,r.ticket,r.planId,r.revision,r.accepted,now,guards);
        case ReceiptKind::Measurement:if(r.planId||r.revision)return false;return s.measurementReceipt(r.session,r.ticket,r.accepted,now,guards);
        case ReceiptKind::Review:if(r.planId||r.revision)return false;return s.reviewReceipt(r.session,r.ticket,r.accepted,now,guards);
        default:return false;
        }
    }
private:
    WizardSlot<SequenceSnapshot> snapshots_;WizardSlot<ServiceReceipt> receipts_;
};
// UI supplies only numerical values and units. Provenance comes from a
// separate trusted local assessment, not user-provided authorization flags.
struct MeasurementEntry {uint64_t session=0,ticket=0;Unit unit{};TemperatureSource source{};double gross=0,tare=0,resolution=0,collectionC=0,temperatureUncertaintyC=0,instrumentUncertainty=0;};
struct MeasurementProvenance {bool stable=false,independent=false,tareConfirmed=false;};
inline bool validateEntry(const SequenceSnapshot& s,const MeasurementEntry& e,const MeasurementProvenance& provenance,const Policy& p,Measurement& out,Normalized& normalized){
    out={};normalized={};Measurement m{e.unit,e.source,e.gross,e.tare,e.resolution,e.collectionC,e.temperatureUncertaintyC,e.instrumentUncertainty,provenance.stable,provenance.independent,provenance.tareConfirmed};
    if(!normalizeStageMeasurement(s,e.session,e.ticket,m,p,normalized))return false;
    out=m;return true;
}
}
