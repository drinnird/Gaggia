#pragma once
// Trusted maintenance integration seam. One non-ISR owner serializes calls,
// including the bound measurement API. No GPIO, remote authorization, or
// operational estimator changes. The returned demand is a SHADOW request;
// a separately qualified machine arbiter must grant actual outputs.
#include "WizardServiceCoordinator.h"
#include "PumpCalibrationRegistry.h"
namespace gaggia::target::wizard {
class PumpMaintenanceSession {
public:
    explicit PumpMaintenanceSession(WizardUiApi& api):coordinator_(capture_,mailbox_,handoff_,api,250000){}
    PumpMaintenanceSession(const PumpMaintenanceSession&)=delete;
    PumpMaintenanceSession& operator=(const PumpMaintenanceSession&)=delete;
    SequenceSnapshot snapshot()const{return sequence_.snapshot();}
    // The reviewed policy and immutable plan come from local commissioning,
    // not HTTP. Capture spans must be distinct and remain alive until close.
    bool begin(uint64_t session,const SequencePlan& plan,const Policy& policy,const PumpCalibration& baseline,
               const PumpCalibrationRegistry& registry,FlowEvidenceWindow* training,size_t trainingCapacity,
               FlowEvidenceWindow* stage,size_t stageCapacity,const CountSnapshot& count,const LocalGuards& guards,
               const DeliveryPermit& permit,bool unrestricted){
        if(started_||!guards.safe()||!guards.interfaceAvailable||!permit.allowed()||!unrestricted||!count.valid||count.edgeRate!=plan.edgeRate||
           !registry.matchesConfiguration(baseline,plan.baselineRevision,plan.edgeRate)||registry.recoveryRequired()||registry.pendingRevision()||(!plan.standalone()&&registry.highestRevision()==UINT32_MAX)||
           !plan.countedVolume()||plan.existingRevision!=registry.observationRevision()||!stage||!stageCapacity||stageCapacity>MaxDeliveryWindows||
           !training||!trainingCapacity||trainingCapacity>MaxDeliveryWindows)return false;
        // Reject overlapping capture/training storage; use integer address
        // difference without pointer ordering across unrelated objects.
        const auto a=reinterpret_cast<uintptr_t>(training),b=reinterpret_cast<uintptr_t>(stage);
        if(a<=b?b-a<trainingCapacity*sizeof(FlowEvidenceWindow):a-b<stageCapacity*sizeof(FlowEvidenceWindow))return false;
        if(!sequence_.begin(plan,policy,baseline,session,count.timeUs,guards))return false;
        started_=true;policy_=policy;stage_=stage;capacity_=stageCapacity;generation_=registry.generation();revision_=plan.standalone()?0:registry.highestRevision()+1;standalone_=plan.standalone();
        if(!coordinator_.begin(session,plan,policy,baseline,revision_,registry.observationModel(),standalone_?nullptr:training,standalone_?0:trainingCapacity,permit)){cancel();return false;}
        open_=true;return true;
    }
    // Local user readiness is consumed per stage, never inferred from a
    // measurement receipt. A rejected readiness event does not run a stage.
    bool authorize(uint64_t session,uint64_t ticket,bool localReady,const CountSnapshot& count,const LocalGuards& guards,const DeliveryPermit& permit,bool unrestricted){
        if(!check(guards,permit,unrestricted))return false;
        if(!handoff_.authorize(sequence_,session,ticket,localReady,count.timeUs,count,guards))return false;
        const auto s=snapshot();
        if(s.kind!=StageKind::Prime&&!recorder_.begin(s,count,policy_,guards,permit,unrestricted,stage_,capacity_)){cancel();return false;}
        return true;
    }
    // Controller-side boundary. No fitting, storage, formatting or service
    // poll here. Collect exact count/pressure boundaries before ticking, then
    // seal when the counted stage ends. Any bad evidence withdraws demand.
    bool tick(const CountSnapshot& count,const control::Sample& pressure,const LocalGuards& guards,const DeliveryPermit& permit,bool unrestricted){
        if(!check(guards,permit,unrestricted))return false;
        const auto before=snapshot();if(before.state==SequenceState::PreviewDone||rejected_)return true;
        if(before.state==SequenceState::Running&&before.kind!=StageKind::Prime&&
           !recorder_.append(count,pressure,guards,permit,unrestricted)){cancel();return false;}
        if(!sequence_.tick(count.timeUs,count,guards)){cancel();return false;}
        const auto after=snapshot();
        if(before.state==SequenceState::Running&&before.kind!=StageKind::Prime&&after.state==SequenceState::Settling&&
           !recorder_.seal(after,guards,permit,unrestricted)){cancel();return false;}
        return true;
    }
    // Service-side boundary, only while outputs are confirmed off. A service
    // receipt cannot energize anything. AwaitPrediction needs a later clock
    // tick before an accepted measurement can advance the sequence.
    bool service(uint64_t now,bool outputsOff,const LocalGuards& guards,const DeliveryPermit& permit,bool unrestricted,const MeasurementProvenance& provenance){
        if(!check(guards,permit,unrestricted))return false;
        auto s=snapshot();if(s.shadowDemand)return false;
        if(!outputsOff){cancel();return false;}
        if(s.state==SequenceState::AwaitReady&&s.kind==StageKind::Verification)handoff_.offer(sequence_);
        if(!coordinator_.pollCaptured(s,recorder_,provenance,permit,now)){cancel();return false;}
        mailbox_.consume(sequence_,now,guards);
        const auto after=snapshot();
        if(after.state==SequenceState::Failed){
            // A completed negative review remains visible, but is ineligible
            // for save. Other failed transactions detach immediately.
            if(rejected_||s.state==SequenceState::AwaitReview){rejected_=true;recorder_.release();return true;}
            cancel();return false;
        }
        if(after.ticket!=s.ticket||after.state==SequenceState::AwaitFit||after.state==SequenceState::AwaitReview)recorder_.release();
        return true;
    }
    bool rejected()const{return rejected_;}
    // Explicit local approval after review, not a side effect of verification.
    // Journal readback precedes registry publication; no operational authority.
    template<class Io> JournalResult save(PumpCalibrationRegistry& registry,PumpCalibrationJournal& journal,Io& io,
               const LocalGuards& guards,const DeliveryPermit& permit,bool unrestricted,const ReviewPermit& approval,const MaintenanceStoragePermit& storage){
        if(!check(guards,permit,unrestricted)||standalone_||rejected_||snapshot().state!=SequenceState::PreviewDone||!approval.allowed()||!storage.allowed())return JournalResult::Busy;
        if(registry.generation()!=generation_||registry.recoveryRequired()||registry.pendingRevision()||!registry.stage(generation_,capture_,approval))return JournalResult::Conflict;
        const auto result=registry.changeDurably(journal,io,CalibrationChange::Approve,generation_,revision_,approval,storage);
        if(result!=JournalResult::Ok&&result!=JournalResult::Unchanged&&!registry.recoveryRequired())registry.discard(generation_,revision_,approval);
        cancel();return result;
    }
    void cancel(){sequence_.cancel();coordinator_.close();recorder_.release();open_=false;}
private:
    bool check(const LocalGuards& guards,const DeliveryPermit& permit,bool unrestricted){
        if(!open_)return false;
        if(!guards.safe()||!guards.interfaceAvailable||!permit.allowed()||!unrestricted){cancel();return false;}
        return true;
    }
    PumpWizardSequence sequence_;WizardCaptureService capture_;WizardServiceMailbox mailbox_;WizardRuntimeHandoff handoff_;WizardStageRecorder recorder_;
    WizardServiceCoordinator coordinator_;Policy policy_{};FlowEvidenceWindow* stage_=nullptr;size_t capacity_=0;
    uint32_t generation_=0,revision_=0;bool started_=false,open_=false,rejected_=false,standalone_=false;
};
}
