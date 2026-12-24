#pragma once
// Native recalibration, service task only. No actuator commands. All limits
// and procedure approval originate in the reviewed local build, not HTTP.
#include "PeripheralCalibration.h"
#include "DeliveryCalibrationJournal.h"
#include "LiveDeliveryCapture.h"
namespace gaggia::target {
struct RuntimeCalibrationPolicy {
    FitPolicy pressure{},temperature{};
    bool reviewed=false,pump=false;
    bool valid()const{return reviewed&&(pressure.valid()||temperature.valid()||pump);}
};
// Capture validation retains the original timestamps, pressure/count and
// rate checks in replay(). Only the minimal data required to replay volume
// under a new candidate is kept afterwards: exact float pressure and clicks.
class RuntimeDeliveryEvidence {
    struct Run {
        FlowEvidenceRun identity{};delivery_detail::FlowTotals totals{};
        std::unique_ptr<float[]> pressures;std::unique_ptr<uint8_t[]> clicks;
    };
public:
    size_t count()const{return count_;}
    double reference(size_t i)const{return i<count_?runs_[i].identity.referenceMl:0;}
    uint64_t shot(size_t i)const{return i<count_?runs_[i].identity.id:0;}
    void releaseReplay(){for(auto& r:runs_){r.pressures.reset();r.clicks.reset();}}
    void clear(){for(auto& r:runs_)r={};count_=0;}
    bool add(const LiveDeliveryCapture& capture,uint32_t token,double measured,const PumpCalibration& baseline,const FlowPreviewPolicy& policy){
        if(count_>=DeliveryRuns||capture.state()!=LiveDeliveryCapture::State::Complete||capture.token()!=token||!policy.valid()||!baseline.valid()||!policy.fit.reference(measured))return false;
        FlowEvidenceRun identity{capture.shot(),capture.initial(),capture.windows(),capture.size(),capture.initial().timeUs,capture.latest().timeUs,measured};
        if(!delivery_detail::distinct(identity.id,identity.referenceStart,identity.referenceEnd,count_?runs_[count_-1].identity.id:0,count_?runs_[count_-1].identity.referenceEnd:0))return false;
        Run next{};if(!delivery_detail::replay(identity,baseline,policy,next.totals))return false;
        next.pressures.reset(new(std::nothrow) float[identity.count]);next.clicks.reset(new(std::nothrow) uint8_t[identity.count]);if(!next.pressures||!next.clicks)return false;
        uint64_t prior=identity.initial.total;
        for(size_t i=0;i<identity.count;++i){const auto& w=identity.windows[i];if(w.count.total<prior||w.count.total-prior>UINT8_MAX)return false;next.pressures[i]=w.pressure.value;next.clicks[i]=uint8_t(w.count.total-prior);prior=w.count.total;}
        identity.windows=nullptr;next.identity=identity;runs_[count_++]=std::move(next);return true;
    }
    DeliveryPreview fit(const PumpCalibration& baseline,const DeliveryBootReview& review)const{
        auto out=fitFlowReferences(count_,baseline,review.policy,review.evidencePermit,
            [&](size_t i,FlowEvidenceRun& run,delivery_detail::FlowTotals& f){run=runs_[i].identity;f=runs_[i].totals;return true;},
            [&](size_t i,const PumpCalibration& candidate,double& volume){
                const auto& r=runs_[i];if(!r.pressures||!r.clicks)return false;PumpRegulation pump(candidate);if(!pump.bindDetectedRate(r.identity.initial.edgeRate))return false;
                volume=0;for(size_t j=0;j<r.identity.count;++j){const auto per=pump.perClick(r.pressures[j]);if(!per.valid)return false;const float ml=float(r.clicks[j])*per.value;if(!std::isfinite(ml)||!std::isfinite(ml/0.05f))return false;volume+=double(ml);}
                return delivery_detail::finitePositive(volume);
            });
        if(out.status==DeliveryStatus::AcceptedPreview){auto c=baseline;c.zeroFlowPerClick=float(out.candidate);if(!usablePumpDomain(c))out.status=DeliveryStatus::ModelOutsidePolicy;}
        return out;
    }
private:
    std::array<Run,DeliveryRuns> runs_{};size_t count_=0;
};
}
