#pragma once
// Bounded capture assembler; records only supplied, timestamped count and
// pressure samples. No physical I/O or authorization. Caller keeps exclusive
// ownership until the service has consumed the sealed span. No heap allocation.
#include "PumpWizardSequence.h"
namespace gaggia::target::wizard {
class WizardStageRecorder {
public:
    bool begin(const SequenceSnapshot& s,const CountSnapshot& initial,const Policy& policy,const LocalGuards& guards,const DeliveryPermit& permit,bool unrestricted,FlowEvidenceWindow* storage,size_t capacity){
        if(active_||sealed_||!guards.safe()||!permit.allowed()||!unrestricted||s.state!=SequenceState::Running||!s.session||!s.ticket||s.kind==StageKind::Prime||(s.kind==StageKind::Verification&&!s.revision)||!initial.valid||!storage||!capacity||capacity>MaxDeliveryWindows||!policy.maxIntervalUs||!policy.maxPressureAgeUs)return false;
        initial_=previous_=initial;session_=s.session;ticket_=s.ticket;revision_=s.revision;kind_=s.kind;policy_=policy;storage_=storage;capacity_=capacity;used_=0;active_=true;return true;
    }
    bool append(const CountSnapshot& count,const control::Sample& pressure,const LocalGuards& guards,const DeliveryPermit& permit,bool unrestricted){
        if(!active_)return false;
        if(!guards.safe()||!permit.allowed()||!unrestricted||used_==capacity_||!count.valid||count.edgeRate!=initial_.edgeRate||count.timeUs<=previous_.timeUs||count.timeUs-previous_.timeUs>policy_.maxIntervalUs||count.total<previous_.total||pressure.time<previous_.timeUs||!control::usable(pressure,count.timeUs,policy_.maxPressureAgeUs,float(policy_.lowPressure),float(policy_.highPressure)))return fail();
        storage_[used_++]={count,pressure};previous_=count;return true;
    }
    bool seal(const SequenceSnapshot& s,const LocalGuards& guards,const DeliveryPermit& permit,bool unrestricted){
        if(!active_||!guards.safe()||!permit.allowed()||!unrestricted||s.shadowDemand||s.session!=session_||s.ticket!=ticket_||s.revision!=revision_||s.kind!=kind_||(s.state!=SequenceState::Settling&&s.state!=SequenceState::AwaitMeasurement&&s.state!=SequenceState::AwaitPrediction))return fail();
        Run candidate{ticket_,s.record.planId,initial_,storage_,used_,kind_==StageKind::Training||s.record.volumeTarget?Pattern::Regular:Pattern::Variable,true,true,true,true};
        if(!stageMatchesRun(s.record,candidate))return fail();
        run_=candidate;active_=false;sealed_=true;return true;
    }
    const Run* run(uint64_t session,uint64_t ticket)const{return sealed_&&session==session_&&ticket==ticket_?&run_:nullptr;}
    // Caller must acknowledge consumption before reuse; no dangling spans.
    void release(){active_=sealed_=false;run_={};storage_=nullptr;capacity_=used_=0;}
private:
    bool fail(){release();return false;}
    CountSnapshot initial_{},previous_{};Policy policy_{};FlowEvidenceWindow* storage_=nullptr;size_t capacity_=0,used_=0;Run run_{};
    uint64_t session_=0,ticket_=0;uint32_t revision_=0;StageKind kind_{};bool active_=false,sealed_=false;
};
}
