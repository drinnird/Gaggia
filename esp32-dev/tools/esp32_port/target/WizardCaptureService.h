#pragma once
// WP48: service-only session. The capture adapter is a trusted producer of
// completed records and immutable windows, not HTTP input. No actuator API.
#include "WizardServiceMailbox.h"
#include <cstring>
namespace gaggia::target::wizard {
enum class WizardCaptureState:uint8_t {Idle,Training,FitReady,VerifyReady,VerifyRunning,PredictionReady,ReviewReady,Complete,Failed};
// Caller owns an exclusive maintenance-only pool for this session. No per-run
// maximum arrays or heap allocation. Training windows are retained until the
// fit's second replay; verification windows are consumed synchronously.
class WizardCaptureService {
public:
    WizardCaptureService()=default;
    WizardCaptureService(const WizardCaptureService&)=delete;
    WizardCaptureService& operator=(const WizardCaptureService&)=delete;
    WizardCaptureState state()const{return state_;}
    size_t retainedWindows()const{return used_;}
    const Fit& fitReport()const{return fit_;}
    const Verification* verification(size_t i)const{return i<verified_+(state_==WizardCaptureState::PredictionReady?1u:0u)&&i<Holdouts?&holdouts_[i]:nullptr;}
    // Read-only, service-owned proof; only a completed new-candidate review
    // can be staged. Standalone verification can never approve a new model.
    const Model* reviewedCandidate(const Policy& p)const{
        return state_==WizardCaptureState::Complete&&purpose_==VerifyPurpose::NewCandidate&&acceptedHoldouts(model_,holdouts_.data(),plan_.verificationCount(),p,plan_.countedVolume())?&model_:nullptr;
    }
    // Bind the reviewed comparison to the same saved revision at commit.
    bool comparisonMatches(uint32_t revision,const Model* saved)const{
        if(!plan_.countedVolume())return true;
        if(!prior_.revision)return !saved&&revision==plan_.baselineRevision;
        if(!saved||revision!=prior_.revision||saved->revision!=prior_.revision||saved->baselineRevision!=prior_.baselineRevision||saved->schema!=prior_.schema||saved->edgeRate!=prior_.edgeRate||saved->count!=prior_.count||saved->lastTrainingId!=prior_.lastTrainingId||saved->lastTrainingEnd!=prior_.lastTrainingEnd||saved->lowPressure!=prior_.lowPressure||saved->highPressure!=prior_.highPressure||saved->baseline.mainsHz!=prior_.baseline.mainsHz||saved->baseline.zeroFlowPerClick!=prior_.baseline.zeroFlowPerClick||saved->baseline.minPressure!=prior_.baseline.minPressure||saved->baseline.maxPressure!=prior_.baseline.maxPressure)return false;
        for(size_t i=0;i<prior_.count;++i)if(saved->knots[i].rate!=prior_.knots[i].rate||saved->knots[i].factor!=prior_.knots[i].factor)return false;
        return true;
    }
    bool begin(uint64_t session,const SequencePlan& plan,const Policy& p,const PumpCalibration& b,uint32_t candidateRevision,
               const Model* existing,FlowEvidenceWindow* pool,size_t capacity,const DeliveryPermit& permit){
        if(state_!=WizardCaptureState::Idle&&state_!=WizardCaptureState::Complete&&state_!=WizardCaptureState::Failed)return false;
        if(!session||session<=session_||!permit.allowed()||!p.valid(b)||!plan.valid(p)||
           (plan.edgeRate!=b.mainsHz&&plan.edgeRate!=2*b.mainsHz))return false;
        const bool standalone=plan.standalone();
        if(standalone){if(candidateRevision||pool||capacity)return false;
            if(existing){if(!existing->valid(p)||existing->revision!=plan.existingRevision||existing->baselineRevision!=plan.baselineRevision||existing->edgeRate!=plan.edgeRate||
              existing->baseline.mainsHz!=b.mainsHz||existing->baseline.zeroFlowPerClick!=b.zeroFlowPerClick||existing->baseline.minPressure!=b.minPressure||existing->baseline.maxPressure!=b.maxPressure)return false;}
            else if(plan.existingRevision!=plan.baselineRevision)return false;
        }else{
            if(!candidateRevision||candidateRevision<=plan.baselineRevision||!pool||!capacity||capacity>MaxDeliveryWindows)return false;
            if(existing&&(!plan.countedVolume()||!existing->valid(p)||existing->revision!=plan.existingRevision||candidateRevision<=existing->revision||existing->baselineRevision!=plan.baselineRevision||existing->edgeRate!=plan.edgeRate||existing->baseline.mainsHz!=b.mainsHz||existing->baseline.zeroFlowPerClick!=b.zeroFlowPerClick||existing->baseline.minPressure!=b.minPressure||existing->baseline.maxPressure!=b.maxPressure))return false;
            if(plan.countedVolume()&&!existing&&plan.existingRevision&&plan.existingRevision!=plan.baselineRevision)return false;
        }
        session_=session;plan_=plan;policy_=p;baseline_=b;candidateRevision_=candidateRevision;pool_=pool;capacity_=capacity;used_=trained_=verified_=0;
        lastTicket_=lastEnd_=preparedTicket_=0;fit_={};model_=standalone&&existing?*existing:Model{};prior_=!standalone&&existing?*existing:Model{};training_={};records_={};holdouts_={};
        purpose_=!standalone?VerifyPurpose::NewCandidate:existing?VerifyPurpose::Existing:VerifyPurpose::Factory;
        state_=standalone?WizardCaptureState::VerifyReady:WizardCaptureState::Training;return true;
    }
    void cancel(){if(state_!=WizardCaptureState::Idle&&state_!=WizardCaptureState::Complete)fail();}
    bool training(const SequenceSnapshot& s,const Run& r,const MeasurementEntry& entry,const MeasurementProvenance& provenance,const DeliveryPermit& permit,ServiceReceipt& receipt){
        receipt={};if(state_!=WizardCaptureState::Training||!stage(s,SequenceState::AwaitMeasurement,StageKind::Training,1+trained_)||s.record.knot!=plan_.knot(trained_)||s.record.revision!=plan_.baselineRevision)return false;
        Measurement m{};Normalized n{};if(!permit.allowed()||!validateEntry(s,entry,provenance,policy_,m,n))return false;
        if(!stageMatchesRun(s.record,r)||r.count>capacity_-used_)return fail();
        // Overlapping capture spans are safe; caller must not overwrite the
        // retained prefix until this session releases the pool.
        std::memmove(pool_+used_,r.windows,r.count*sizeof(FlowEvidenceWindow));
        auto& t=training_[trained_];t={r,m,s.record.knot};t.run.windows=pool_+used_;records_[trained_]=s.record;used_+=r.count;
        lastTicket_=s.ticket;lastEnd_=s.record.end;++trained_;
        if(trained_==plan_.trainingCount())state_=WizardCaptureState::FitReady;
        receipt={session_,s.ticket,0,0,ReceiptKind::Measurement,true};return true;
    }
    bool fitCandidate(const SequenceSnapshot& s,const DeliveryPermit& permit,ServiceReceipt& receipt){
        receipt={};if(state_!=WizardCaptureState::FitReady||!stage(s,SequenceState::AwaitFit,StageKind::Training,trained_,false)||s.ticket!=lastTicket_)return false;
        const bool ok=plan_.quickVolume()?stageMatchesRun(records_[0],training_[0].run)&&fitQuick(training_[0],baseline_,prior_.revision?&prior_:nullptr,plan_.baselineRevision,candidateRevision_,plan_.holdouts[0].knot,policy_,permit,fit_):fitCompletedStages(records_.data(),training_.data(),trained_,plan_.knots(),baseline_,plan_.baselineRevision,candidateRevision_,policy_,permit,fit_);
        release();if(!ok)return fail();model_=fit_.model;state_=WizardCaptureState::VerifyReady;
        receipt={session_,s.ticket,0,model_.revision,ReceiptKind::Fit,true};return true;
    }
    bool prepare(const SequenceSnapshot& s,const Plan& controllerPlan,uint64_t now,const DeliveryPermit& permit){
        if(state_!=WizardCaptureState::VerifyReady||verified_>=plan_.verificationCount()||s.session!=session_||s.state!=SequenceState::AwaitReady||s.shadowDemand||s.kind!=StageKind::Verification||s.index!=1+plan_.trainingCount()+verified_||s.total!=plan_.stages()||s.ticket<=lastTicket_||s.revision!=revision()||now<lastEnd_)return false;
        auto& v=holdouts_[verified_];const auto& p=plan_.holdouts[verified_];
        if(!controllerPlan.same(p))return false;
        const bool ok=purpose_==VerifyPurpose::Factory?v.beginFactory(baseline_,revision(),plan_.edgeRate,p,s.ticket,now,policy_,permit):v.begin(model_,p,s.ticket,now,policy_,permit,purpose_,prior_.revision?&prior_:nullptr);
        if(!ok)return fail();
        preparedTicket_=s.ticket;state_=WizardCaptureState::VerifyRunning;return true;
    }
    uint64_t preparedClicks()const{return state_==WizardCaptureState::VerifyRunning&&verified_<plan_.verificationCount()?holdouts_[verified_].targetClicks():0;}
    bool freeze(const SequenceSnapshot& s,const Run& run,uint64_t now,const DeliveryPermit& permit,ServiceReceipt& receipt){
        receipt={};if(state_!=WizardCaptureState::VerifyRunning||!stage(s,SequenceState::AwaitPrediction,StageKind::Verification,1+plan_.trainingCount()+verified_)||s.ticket!=preparedTicket_||s.revision!=revision()||s.record.revision!=s.revision||s.record.planId!=plan_.holdouts[verified_].id)return false;
        if(!freezeCompletedStage(s.record,run,holdouts_[verified_],now,permit))return fail();
        state_=WizardCaptureState::PredictionReady;receipt={session_,s.ticket,s.record.planId,revision(),ReceiptKind::Prediction,true};return true;
    }
    bool measure(const SequenceSnapshot& s,const MeasurementEntry& entry,const MeasurementProvenance& provenance,uint64_t now,const DeliveryPermit& permit,ServiceReceipt& receipt){
        receipt={};if(state_!=WizardCaptureState::PredictionReady||!stage(s,SequenceState::AwaitMeasurement,StageKind::Verification,1+plan_.trainingCount()+verified_)||s.ticket!=preparedTicket_||s.revision!=revision()||s.record.revision!=s.revision)return false;
        Measurement m{};Normalized n{};if(!validateEntry(s,entry,provenance,policy_,m,n))return false;
        if(!measureCompletedVerification(s,holdouts_[verified_],m,now,permit))return fail();
        lastTicket_=s.ticket;lastEnd_=s.record.end;++verified_;state_=verified_==plan_.verificationCount()?WizardCaptureState::ReviewReady:WizardCaptureState::VerifyReady;
        receipt={session_,s.ticket,0,0,ReceiptKind::Measurement,true};return true;
    }
    bool review(const SequenceSnapshot& s,ServiceReceipt& receipt){
        receipt={};if(state_!=WizardCaptureState::ReviewReady||!stage(s,SequenceState::AwaitReview,StageKind::Verification,plan_.stages()-1,false)||s.ticket!=lastTicket_||s.revision!=revision())return false;
        const bool ok=purpose_==VerifyPurpose::Factory?acceptedFactoryHoldouts(baseline_,revision(),plan_.edgeRate,holdouts_.data(),plan_.verificationCount(),policy_):purpose_==VerifyPurpose::Existing?acceptedExistingHoldouts(model_,holdouts_.data(),plan_.verificationCount(),policy_):acceptedHoldouts(model_,holdouts_.data(),plan_.verificationCount(),policy_,plan_.countedVolume());
        state_=ok?WizardCaptureState::Complete:WizardCaptureState::Failed;receipt={session_,s.ticket,0,0,ReceiptKind::Review,ok};return true;
    }
private:
    uint32_t revision()const{return purpose_==VerifyPurpose::Factory?plan_.baselineRevision:model_.revision;}
    bool stage(const SequenceSnapshot& s,SequenceState expected,StageKind kind,size_t index,bool fresh=true)const{
        const auto& r=s.record;return s.session==session_&&s.state==expected&&!s.shadowDemand&&s.kind==kind&&s.index==index&&s.total==plan_.stages()&&r.complete&&r.session==session_&&r.ticket==s.ticket&&r.kind==kind&&r.edgeRate==plan_.edgeRate&&r.end>r.begin&&r.clicks&&(!fresh||(s.ticket>lastTicket_&&r.begin>lastEnd_));
    }
    void release(){pool_=nullptr;capacity_=used_=0;for(auto& t:training_)t.run.windows=nullptr;}
    bool fail(){release();state_=WizardCaptureState::Failed;for(auto& v:holdouts_)v.cancel();return false;}
    WizardCaptureState state_=WizardCaptureState::Idle;VerifyPurpose purpose_{};uint64_t session_=0,lastTicket_=0,lastEnd_=0,preparedTicket_=0;
    SequencePlan plan_{};Policy policy_{};PumpCalibration baseline_{};uint32_t candidateRevision_=0;
    FlowEvidenceWindow* pool_=nullptr;size_t capacity_=0,used_=0,trained_=0,verified_=0;
    std::array<Training,MaxTraining> training_{};std::array<StageRecord,MaxTraining> records_{};Fit fit_{};Model model_{},prior_{};std::array<Verification,Holdouts> holdouts_{};
};
}
