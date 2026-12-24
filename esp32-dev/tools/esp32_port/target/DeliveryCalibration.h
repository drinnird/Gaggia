#pragma once
// Offline replay of independently collected reference evidence. No sampling,
// actuator authority, settings updates, network or storage access.
#include "CalibrationEvidence.h"
#include "ShotEstimator.h"
#include <cstddef>
namespace gaggia::target {
constexpr size_t DeliveryRuns=6,FitRuns=3,MaxDeliveryWindows=2048;
enum class DeliveryStatus:uint8_t {Denied,InvalidEvidence,InsufficientCoverage,ModelOutsidePolicy,Residual,AcceptedPreview};
struct DeliveryPermit {
    CalibrationPermit local{};
    bool independentReference=false,matchedIntervals=false;
    bool allowed()const{return local.allowed()&&independentReference&&matchedIntervals;}
};
struct DeliveryFitPolicy {
    double minReference=0,maxReference=0,minSpan=0,maxAbsoluteError=0,maxRelativeError=0;
    bool valid()const{return std::isfinite(minReference)&&minReference>0&&std::isfinite(maxReference)&&maxReference>minReference&&std::isfinite(minSpan)&&minSpan>0&&minSpan<=maxReference-minReference&&std::isfinite(maxAbsoluteError)&&maxAbsoluteError>=0&&std::isfinite(maxRelativeError)&&maxRelativeError>=0&&maxRelativeError<=1;}
    bool reference(double x)const{return std::isfinite(x)&&x>=minReference&&x<=maxReference;}
};
struct DeliveryPreview {
    DeliveryStatus status=DeliveryStatus::Denied;
    double candidate=0,legacyError[DeliveryRuns]{},candidateError[DeliveryRuns]{},legacyHoldoutRmse=0,candidateHoldoutRmse=0;
};
namespace delivery_detail {
inline DeliveryPreview reject(DeliveryStatus status){DeliveryPreview r;r.status=status;return r;}
inline bool finitePositive(double x){return std::isfinite(x)&&x>0;}
inline bool distinct(uint64_t id,uint64_t begin,uint64_t end,uint64_t lastId,uint64_t lastEnd){return id>lastId&&end>begin&&(!lastId||begin>lastEnd);}
inline bool coverage(const double (&v)[DeliveryRuns],double minSpan){
    // Both the fit and the independent holdout group must span the requested
    // reference range; no repeated copies of one operating point suffice.
    for(size_t first:{size_t(0),FitRuns}){double low=v[first],high=low;for(size_t i=first+1;i<first+FitRuns;++i){low=std::fmin(low,v[i]);high=std::fmax(high,v[i]);}if(!std::isfinite(high-low)||high-low<minSpan)return false;}
    return true;
}
inline DeliveryPreview evaluate(double candidate,const double (&reference)[DeliveryRuns],const double (&base)[DeliveryRuns],const double (&corrected)[DeliveryRuns],const DeliveryFitPolicy& policy){
    DeliveryPreview out;out.candidate=candidate;double before=0,after=0;
    for(size_t i=0;i<DeliveryRuns;++i){
        const double old=base[i]-reference[i],now=corrected[i]-reference[i],bound=policy.maxAbsoluteError+policy.maxRelativeError*reference[i];
        if(!std::isfinite(old)||!std::isfinite(now)||!std::isfinite(bound)||std::fabs(now)>bound)return reject(DeliveryStatus::Residual);
        out.legacyError[i]=old;out.candidateError[i]=now;
        if(i>=FitRuns){before+=old*old;after+=now*now;}
    }
    // Holdout must not worsen, allowing only roundoff in numerical replay.
    if(!std::isfinite(before)||!std::isfinite(after)||after>before+1e-12)return reject(DeliveryStatus::Residual);
    out.legacyHoldoutRmse=std::sqrt(before/FitRuns);out.candidateHoldoutRmse=std::sqrt(after/FitRuns);out.status=DeliveryStatus::AcceptedPreview;return out;
}
}
struct FlowEvidenceWindow {CountSnapshot count{};control::Sample pressure{};};
struct FlowEvidenceRun {
    uint64_t id=0;CountSnapshot initial{};
    const FlowEvidenceWindow* windows=nullptr;size_t count=0;
    uint64_t referenceStart=0,referenceEnd=0;double referenceMl=0;
};
struct FlowPreviewPolicy {
    DeliveryFitPolicy fit{};uint64_t maxIntervalUs=0,maxPressureAgeUs=0,minClicks=0;
    double minPressureSpan=0,maxZeroFlowShift=0;
    bool valid()const{return fit.valid()&&maxIntervalUs&&maxPressureAgeUs&&minClicks&&std::isfinite(minPressureSpan)&&minPressureSpan>0&&std::isfinite(maxZeroFlowShift)&&maxZeroFlowShift>=0;}
};
namespace delivery_detail {
struct FlowTotals {double volume=0,meanPressure=0;uint64_t clicks=0;};
inline bool replay(const FlowEvidenceRun& run,const PumpCalibration& calibration,const FlowPreviewPolicy& policy,FlowTotals& out){
    out={};if(!run.windows||!run.count||run.count>MaxDeliveryWindows||run.referenceStart!=run.initial.timeUs||!policy.fit.reference(run.referenceMl))return false;
    PumpRegulation pump(calibration);FlowAccounting account(policy.maxIntervalUs);if(!pump.bindDetectedRate(run.initial.edgeRate)||!account.begin(run.initial))return false;
    uint64_t previous=run.initial.timeUs;double weighted=0;
    for(size_t i=0;i<run.count;++i){const auto& w=run.windows[i];
        if(w.pressure.time<previous||!control::usable(w.pressure,w.count.timeUs,policy.maxPressureAgeUs,calibration.minPressure,calibration.maxPressure))return false;
        const auto f=account.update(w.count,w.pressure.value,pump);if(!f.valid||out.clicks>UINT64_MAX-f.clicks)return false;
        out.clicks+=f.clicks;out.volume+=double(f.ml);weighted+=double(w.pressure.value)*double(f.clicks);previous=w.count.timeUs;
    }
    if(previous!=run.referenceEnd||out.clicks<policy.minClicks||!finitePositive(out.volume)||!std::isfinite(weighted))return false;
    out.meanPressure=weighted/double(out.clicks);return std::isfinite(out.meanPressure);
}
}
// Fit only the existing zero-flow-per-click constant, retaining the original
// pressure-dependent curve. Candidate value uses the existing 60-Hz-normalized
// units. Reference is measured delivered water, NOT estimated cup weight.
// Shared coefficient fit for original raw-window replay and bounded runtime
// capture summaries. The provider must validate each original run before
// returning totals; its second pass recomputes volume with the candidate.
template<class First,class Second> inline DeliveryPreview fitFlowReferences(size_t count,const PumpCalibration& baseline,const FlowPreviewPolicy& policy,const DeliveryPermit& permit,First first,Second second){
    using namespace delivery_detail;
    if(!permit.allowed())return {};
    if(count!=DeliveryRuns||!baseline.valid()||!policy.valid())return reject(DeliveryStatus::InvalidEvidence);
    double refs[DeliveryRuns]{},old[DeliveryRuns]{},next[DeliveryRuns]{},pressure[DeliveryRuns]{},num=0,den=0;uint64_t lastId=0,lastEnd=0;
    for(size_t i=0;i<count;++i){FlowEvidenceRun run{};FlowTotals f{};
        if(!first(i,run,f)||!distinct(run.id,run.referenceStart,run.referenceEnd,lastId,lastEnd))return reject(DeliveryStatus::InvalidEvidence);
        lastId=run.id;lastEnd=run.referenceEnd;refs[i]=run.referenceMl;old[i]=f.volume;pressure[i]=f.meanPressure;
        if(i<FitRuns){const unsigned rate=run.initial.edgeRate;const unsigned hz=rate>60?rate/2:rate;const double x=double(f.clicks)*60.0/double(hz);num+=x*(refs[i]-old[i]);den+=x*x;}
    }
    if(!coverage(refs,policy.fit.minSpan)||!coverage(pressure,policy.minPressureSpan))return reject(DeliveryStatus::InsufficientCoverage);
    if(!finitePositive(den)||!std::isfinite(num))return reject(DeliveryStatus::ModelOutsidePolicy);
    const double shift=num/den,value=double(baseline.zeroFlowPerClick)+shift;
    if(!std::isfinite(shift)||std::fabs(shift)>policy.maxZeroFlowShift||!finitePositive(value)||value>std::numeric_limits<float>::max())return reject(DeliveryStatus::ModelOutsidePolicy);
    auto candidate=baseline;candidate.zeroFlowPerClick=static_cast<float>(value);
    if(!candidate.valid()||std::fabs(double(candidate.zeroFlowPerClick)-double(baseline.zeroFlowPerClick))>policy.maxZeroFlowShift)return reject(DeliveryStatus::ModelOutsidePolicy);
    for(size_t i=0;i<count;++i)if(!second(i,candidate,next[i]))return reject(DeliveryStatus::ModelOutsidePolicy);
    return evaluate(double(candidate.zeroFlowPerClick),refs,old,next,policy.fit);
}
inline DeliveryPreview previewFlowDelivery(const FlowEvidenceRun* runs,size_t count,const PumpCalibration& baseline,const FlowPreviewPolicy& policy,const DeliveryPermit& permit){
    if(!permit.allowed())return {};
    if(!runs)return delivery_detail::reject(DeliveryStatus::InvalidEvidence);
    return fitFlowReferences(count,baseline,policy,permit,
        [&](size_t i,FlowEvidenceRun& run,delivery_detail::FlowTotals& f){run=runs[i];return delivery_detail::replay(run,baseline,policy,f);},
        [&](size_t i,const PumpCalibration& candidate,double& volume){delivery_detail::FlowTotals f{};if(!delivery_detail::replay(runs[i],candidate,policy,f))return false;volume=f.volume;return true;});
}
struct WeightEvidenceRun {
    uint64_t id=0,begin=0,end=0,predictionAt=0,referenceStart=0,referenceEnd=0;
    ShotEstimate prediction{};double referenceGrams=0;
};
struct WeightPreviewPolicy {
    DeliveryFitPolicy fit{};double minGain=0,maxGain=0,minPredictedGrams=0,maxPredictedGrams=0;
    bool valid()const{return fit.valid()&&delivery_detail::finitePositive(minGain)&&std::isfinite(maxGain)&&maxGain>=minGain&&delivery_detail::finitePositive(minPredictedGrams)&&std::isfinite(maxPredictedGrams)&&maxPredictedGrams>minPredictedGrams;}
};
// Weight is a separate measured-cup reference and a final-estimate comparison.
// A fitted gain does not calibrate transient yield or predictive stop timing.
inline DeliveryPreview previewPredictiveWeight(const WeightEvidenceRun* runs,size_t count,const WeightPreviewPolicy& policy,const DeliveryPermit& permit){
    using namespace delivery_detail;
    if(!permit.allowed())return {};
    if(!runs||count!=DeliveryRuns||!policy.valid())return reject(DeliveryStatus::InvalidEvidence);
    double refs[DeliveryRuns]{},old[DeliveryRuns]{},next[DeliveryRuns]{},num=0,den=0;uint64_t lastId=0,lastEnd=0;
    for(size_t i=0;i<count;++i){const auto& r=runs[i];const auto& p=r.prediction;
        if(!distinct(r.id,r.begin,r.end,lastId,lastEnd)||r.predictionAt!=r.end||r.referenceStart!=r.begin||r.referenceEnd!=r.end||!p.valid||!p.output||!p.clicks||!policy.fit.reference(r.referenceGrams)||!std::isfinite(p.weight)||p.weight<policy.minPredictedGrams||p.weight>policy.maxPredictedGrams)return reject(DeliveryStatus::InvalidEvidence);
        lastId=r.id;lastEnd=r.end;old[i]=p.weight;refs[i]=r.referenceGrams;
        if(i<FitRuns){num+=old[i]*refs[i];den+=old[i]*old[i];}
    }
    if(!coverage(refs,policy.fit.minSpan))return reject(DeliveryStatus::InsufficientCoverage);
    if(!finitePositive(den)||!std::isfinite(num))return reject(DeliveryStatus::ModelOutsidePolicy);
    const double gain=num/den;if(!std::isfinite(gain)||gain<policy.minGain||gain>policy.maxGain)return reject(DeliveryStatus::ModelOutsidePolicy);
    for(size_t i=0;i<count;++i)next[i]=gain*old[i];
    return evaluate(gain,refs,old,next,policy.fit);
}
}
