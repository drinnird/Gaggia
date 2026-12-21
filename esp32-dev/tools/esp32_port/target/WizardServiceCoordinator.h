#pragma once
// Single service-owner integration of the controller's ticketed shadow
// sequence, capture/fitting, frozen verification and measurement API.
// The controller alone offers plans and authorizes stages. This object never
// commands the pump, changes calibration, persists data or manufactures
// capture provenance. A trusted capture owner supplies immutable spans.
#include "WizardRuntimeHandoff.h"
#include "WizardStageRecorder.h"
#include "WizardUiApi.h"
namespace gaggia::target::wizard {
class WizardServiceCoordinator {
public:
    WizardServiceCoordinator(WizardCaptureService& capture,WizardServiceMailbox& box,WizardRuntimeHandoff& join,WizardUiApi& api,uint64_t maxAge):capture_(capture),box_(box),join_(join),api_(api),ui_(capture,box,maxAge){}
    WizardServiceCoordinator(const WizardServiceCoordinator&)=delete;
    WizardServiceCoordinator& operator=(const WizardServiceCoordinator&)=delete;
    ~WizardServiceCoordinator(){close();}
    // Explicit trusted local service initialization. No browser start route.
    bool begin(uint64_t session,const SequencePlan& plan,const Policy& p,const PumpCalibration& baseline,uint32_t candidate,const Model* existing,FlowEvidenceWindow* pool,size_t capacity,const DeliveryPermit& permit){
        if(session_||bound_||!capture_.begin(session,plan,p,baseline,candidate,existing,pool,capacity,permit))return false;
        session_=session;last_=ticket_=0;pending_={};bound_=true;api_.bind(&ui_);return true;
    }
    // The immutable snapshot must come from the trusted controller mailbox.
    // Run storage remains owned by the capture producer until next publication
    // or close. Missing capture is never substituted with synthetic evidence.
    bool poll(const SequenceSnapshot& s,const Run* run,const MeasurementProvenance& provenance,const DeliveryPermit& permit,uint64_t now){
        if(!bound_||s.session!=session_||now<last_||s.ticket<ticket_)return false;
        if(!permit.allowed()||s.state==SequenceState::Cancelled){close();return false;}
        if(s.state==SequenceState::Failed){
            if(capture_.state()!=WizardCaptureState::Failed){close();return false;}
            return ui_.publish(s,nullptr,{},permit,now);
        }
        last_=now;ticket_=s.ticket;
        ui_.poll();
        if(pending_.session){if(box_.submit(pending_))pending_={};return true;}
        if(!ui_.publish(s,s.kind==StageKind::Training&&s.state==SequenceState::AwaitMeasurement?run:nullptr,provenance,permit,now))return false;
        ServiceReceipt r{};
        if(s.shadowDemand)return true;
        switch(s.state){
        case SequenceState::AwaitReady:if(s.kind==StageKind::Verification)join_.prepare(capture_,now,permit);break;
        case SequenceState::AwaitFit:if(capture_.state()==WizardCaptureState::FitReady&&!capture_.fitCandidate(s,permit,r)){close();return false;}break;
        case SequenceState::AwaitPrediction:if(capture_.state()==WizardCaptureState::VerifyRunning&&run&&!capture_.freeze(s,*run,now,permit,r)){close();return false;}break;
        case SequenceState::AwaitReview:if(capture_.state()==WizardCaptureState::ReviewReady&&!capture_.review(s,r)){close();return false;}break;
        default:break;
        }
        if(r.session&&!box_.submit(r))pending_=r;
        return true;
    }
    // Service-side use after an explicit immutable capture ownership handoff.
    // Training retains this span until measurement acceptance; the producer
    // must not release it merely because pollCaptured returned true.
    bool pollCaptured(const SequenceSnapshot& s,const WizardStageRecorder& recorder,const MeasurementProvenance& provenance,const DeliveryPermit& permit,uint64_t now){
        return poll(s,recorder.run(s.session,s.ticket),provenance,permit,now);
    }
    void close(){if(bound_){api_.bind(nullptr);capture_.cancel();bound_=false;pending_={};}}
private:
    WizardCaptureService& capture_;WizardServiceMailbox& box_;WizardRuntimeHandoff& join_;WizardUiApi& api_;WizardUiBridge ui_;
    ServiceReceipt pending_{};uint64_t session_=0,ticket_=0,last_=0;bool bound_=false;
};
// SDK adapter binds to the same authenticated calibration API; caller owns lifetime.
WizardServiceCoordinator makeLocalCalibrationCoordinator(WizardCaptureService&,WizardServiceMailbox&,WizardRuntimeHandoff&);
}
