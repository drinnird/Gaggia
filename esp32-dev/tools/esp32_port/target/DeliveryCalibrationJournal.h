#pragma once
// Local, prelaunch delivery commissioning. Stores only the reviewed normalized
// coefficient, never modifies pressure/temperature limits or creates authority.
#include "DeliveryCalibration.h"
#include "DeliveryEvidenceImport.h"
#include "PersistenceOwner.h"
namespace gaggia::target {
struct DeliveryBootReview {
    FlowPreviewPolicy policy{};
    DeliveryPermit evidencePermit{};
    bool reviewedForController=false;
    // Native operational review checks the full declared domain, not just
    // the six sampled points. Legacy diagnostic fixtures retain their scope.
    bool requireUsableDomain=false;
    bool allowed()const{return reviewedForController&&policy.valid()&&evidencePermit.allowed();}
    // The nominal model needs no independent measured-delivery receipt. This
    // grants neither fit/commit permission nor access to saved measured records.
    bool nominalAllowed()const{return reviewedForController;}
};
struct DeliveryBootInput {
    DeliveryBootReview review{};
    const FlowEvidenceRun* runs=nullptr;size_t count=0;
    const uint8_t* captureBundle=nullptr;size_t captureBundleSize=0;
    bool useLocalImport=false; // target adapter resolves a local USB import before fit
    bool allowFactoryBaseline=false; // explicit reviewed factory-model startup; no synthetic journal
    bool startupAllowed()const{
        return review.allowed()||(allowFactoryBaseline&&!useLocalImport&&!runs&&!count&&!captureBundle&&!captureBundleSize&&review.nominalAllowed());
    }
};
// GFD1, fixed little-endian binary32. CRC is damage detection, NOT authentication.
// The trusted commissioning caller reviews the baseline, policy and applicable
// record on each boot. Do not use this record as independent safety evidence.
class DeliveryCalibrationJournal {
public:
    static constexpr size_t ImageSize=32;
    using Image=std::array<uint8_t,ImageSize>;
    uint32_t sequence()const{return sequence_;}
    bool ready()const{return ready_&&!uncertain_;}
    bool present()const{return ready()&&active_>=0;}
    float coefficient()const{return coefficient_;}
    template<class Io> JournalResult boot(Io& io,const PumpCalibration& baseline,const DeliveryBootReview& review,const BootStoragePermit& permit,bool allowEmptyNominal=false){
        if(!permit.allowed())return JournalResult::Busy;
        return load(io,baseline,review,allowEmptyNominal);
    }
    template<class Io> JournalResult openForMaintenance(Io& io,const PumpCalibration& baseline,const DeliveryBootReview& review,const MaintenanceStoragePermit& permit){
        if(!permit.allowed())return JournalResult::Busy;
        return load(io,baseline,review);
    }
private:
    template<class Io> JournalResult load(Io& io,const PumpCalibration& baseline,const DeliveryBootReview& review,bool allowEmptyNominal=false){
        if(ready_||(!review.allowed()&&!(allowEmptyNominal&&review.nominalAllowed())))return JournalResult::Busy;
        if(!baseline.valid())return JournalResult::Corrupt;
        auto a=inspect(io,0,baseline,review),b=inspect(io,1,baseline,review);
        if(a.status==SlotRead::IoError||b.status==SlotRead::IoError)return JournalResult::IoError;
        if(!review.allowed()&&(a.status!=SlotRead::Missing||b.status!=SlotRead::Missing))return JournalResult::Unavailable;
        if(!a.valid&&!b.valid){if(a.status!=SlotRead::Missing||b.status!=SlotRead::Missing)return JournalResult::Corrupt;baseline_=baseline;ready_=true;return JournalResult::Empty;}
        if(a.valid&&b.valid&&a.seq==b.seq&&a.value!=b.value)return JournalResult::Conflict;
        active_=a.valid&&(!b.valid||a.seq>=b.seq)?0:1;auto c=active_==0?a:b;
        baseline_=baseline;sequence_=c.seq;coefficient_=c.value;ready_=true;return JournalResult::Ok;
    }
public:
    template<class Io> JournalResult fitAndCommit(Io& io,const FlowEvidenceRun* runs,size_t count,const DeliveryBootReview& review,const BootStoragePermit& permit,DeliveryPreview& preview){
        preview={};if(!permit.allowed()||!review.allowed())return JournalResult::Busy;
        if(!ready())return JournalResult::Unavailable;
        // Recompute from independent, interval-matched reference data, not an
        // arbitrary number supplied by a web field or a previous preview.
        preview=previewFlowDelivery(runs,count,baseline_,review.policy,review.evidencePermit);
        return commitEvaluated(io,review,preview);
    }
    // Called only with a firmware-generated result, in the exclusive storage
    // owner. Never expose a coefficient setter to the HTTP request parser.
    template<class Io> JournalResult commitReviewed(Io& io,const DeliveryBootReview& review,const MaintenanceStoragePermit& permit,DeliveryPreview& preview){
        if(!permit.allowed()||!review.allowed())return JournalResult::Busy;
        if(!ready())return JournalResult::Unavailable;
        return commitEvaluated(io,review,preview);
    }
private:
    template<class Io> JournalResult commitEvaluated(Io& io,const DeliveryBootReview& review,DeliveryPreview& preview){
        if(preview.status!=DeliveryStatus::AcceptedPreview)return JournalResult::Corrupt;
        if(!admit(baseline_,static_cast<float>(preview.candidate),review)){preview.status=DeliveryStatus::ModelOutsidePolicy;return JournalResult::Corrupt;}
        const auto value=static_cast<float>(preview.candidate);
        if(present()&&coefficient_==value){const auto image=encode(sequence_,baseline_,value);auto m=io.matches(active_,image.data(),image.size());if(m!=SlotMatch::Equal)uncertain_=true;return m==SlotMatch::Equal?JournalResult::Unchanged:JournalResult::VerifyFailed;}
        if(sequence_==UINT32_MAX)return JournalResult::Conflict;
        const auto bytes=encode(sequence_+1,baseline_,value);const int dest=active_==0?1:0;
        if(!io.write(dest,bytes.data(),bytes.size())){uncertain_=true;return JournalResult::IoError;}
        if(io.matches(dest,bytes.data(),bytes.size())!=SlotMatch::Equal){uncertain_=true;return JournalResult::VerifyFailed;}
        active_=dest;++sequence_;coefficient_=value;return JournalResult::Ok;
    }
public:
    bool apply(PumpCalibration& calibration,const DeliveryBootReview& review,const BootStoragePermit& permit)const{
        if(!permit.allowed()||!review.allowed()||!present()||!same(calibration,baseline_)||!admit(baseline_,coefficient_,review))return false;
        calibration.zeroFlowPerClick=coefficient_;return true;
    }
private:
    static_assert(sizeof(float)==4&&std::numeric_limits<float>::is_iec559);
    struct Candidate {SlotRead status=SlotRead::Invalid;bool valid=false;uint32_t seq=0;float value=0;};
    static bool same(const PumpCalibration& a,const PumpCalibration& b){return a.mainsHz==b.mainsHz&&a.zeroFlowPerClick==b.zeroFlowPerClick&&a.minPressure==b.minPressure&&a.maxPressure==b.maxPressure;}
    static bool admit(PumpCalibration baseline,float value,const DeliveryBootReview& review){const auto original=baseline.zeroFlowPerClick;baseline.zeroFlowPerClick=value;return baseline.valid()&&std::fabs(double(value)-double(original))<=review.policy.maxZeroFlowShift&&(!review.requireUsableDomain||usablePumpDomain(baseline));}
    static void put(uint8_t* p,uint32_t v){for(unsigned i=0;i<4;++i)p[i]=uint8_t(v>>(8*i));}
    static uint32_t get(const uint8_t* p){uint32_t v=0;for(unsigned i=0;i<4;++i)v|=uint32_t(p[i])<<(8*i);return v;}
    static void putFloat(uint8_t* p,float f){uint32_t n=0;std::memcpy(&n,&f,4);put(p,n);}
    static float getFloat(const uint8_t* p){uint32_t n=get(p);float f=0;std::memcpy(&f,&n,4);return f;}
    static Image encode(uint32_t seq,const PumpCalibration& b,float value){Image x{};put(x.data(),0x31444647);put(x.data()+4,seq);put(x.data()+8,b.mainsHz);putFloat(x.data()+12,b.zeroFlowPerClick);putFloat(x.data()+16,b.minPressure);putFloat(x.data()+20,b.maxPressure);putFloat(x.data()+24,value);put(x.data()+28,ProfileLibrary::checksum(x.data(),28));return x;}
    template<class Io> static Candidate inspect(Io& io,int slot,const PumpCalibration& baseline,const DeliveryBootReview& review){Candidate c;Image x{};size_t n=0;c.status=io.read(slot,x.data(),x.size(),n);if(c.status!=SlotRead::Ok||n!=x.size()||get(x.data())!=0x31444647||get(x.data()+28)!=ProfileLibrary::checksum(x.data(),28))return c;
        c.seq=get(x.data()+4);c.value=getFloat(x.data()+24);const PumpCalibration stored{get(x.data()+8),getFloat(x.data()+12),getFloat(x.data()+16),getFloat(x.data()+20)};
        c.valid=c.seq&&same(baseline,stored)&&admit(baseline,c.value,review);return c;}
    PumpCalibration baseline_{};float coefficient_=0;uint32_t sequence_=0;int active_=-1;bool ready_=false,uncertain_=false;
};
// Common real/host prelaunch path. Missing, incompatible or unreviewed stored
// calibration is a boot failure unless fresh accepted reference evidence is
// supplied. No fixture fallback and no live coefficient replacement.
template<class Io> JournalResult restoreDeliveryCalibration(Io& io,PumpCalibration& config,const DeliveryBootInput& input,const BootStoragePermit& permit,DeliveryPreview& preview){
    preview={};if(!permit.allowed()||!input.startupAllowed())return JournalResult::Busy;
    if(input.useLocalImport||bool(input.runs)!=bool(input.count)||bool(input.captureBundle)!=bool(input.captureBundleSize)||(input.runs&&input.captureBundle))return JournalResult::Corrupt;
    // An explicitly selected factory-only platform does not use the retired
    // six-run GFD1 journal at all. Old files are left untouched, never applied
    // to the factory baseline, and can still be restored by a measured build.
    // Quick/Advanced corrections live in their own journal and are unaffected.
    if(input.allowFactoryBaseline&&!input.review.allowed())
        return usablePumpDomain(config)?JournalResult::Empty:JournalResult::Corrupt;
    DeliveryEvidenceImport imported;
    if(input.captureBundle&&!imported.decode(input.captureBundle,input.captureBundleSize))return JournalResult::Corrupt;
    const auto* runs=input.captureBundle?imported.runs():input.runs;const auto count=input.captureBundle?DeliveryRuns:input.count;
    DeliveryCalibrationJournal j;auto r=j.boot(io,config,input.review,permit,input.allowFactoryBaseline&&!runs);
    if(r!=JournalResult::Ok&&r!=JournalResult::Empty)return r;
    if(r==JournalResult::Empty&&!runs&&input.allowFactoryBaseline)
        return usablePumpDomain(config)?JournalResult::Empty:JournalResult::Corrupt;
    if(runs){r=j.fitAndCommit(io,runs,count,input.review,permit,preview);if(r!=JournalResult::Ok&&r!=JournalResult::Unchanged)return r;}
    return j.apply(config,input.review,permit)?JournalResult::Ok:JournalResult::Unavailable;
}
}
