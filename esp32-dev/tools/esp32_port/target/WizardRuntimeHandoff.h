#pragma once
// Shadow controller/service join for pre-run verification. No actuator,
// GPIO, measurement UI, allocation or service calls in controller methods.
#include "WizardCaptureService.h"
namespace gaggia::target::wizard {
struct VerificationOffer {SequenceSnapshot snapshot{};Plan plan{};};
struct VerificationPrepared {uint64_t session=0,ticket=0,planId=0;uint32_t revision=0;uint64_t targetClicks=0;};
class WizardRuntimeHandoff {
public:
    // Controller owner. Call while pump off; publish each ticket once.
    bool offer(const PumpWizardSequence& sequence){
        const auto s=sequence.snapshot();pollPrepared();
        if(s.state!=SequenceState::AwaitReady||s.kind!=StageKind::Verification||s.ticket==offered_.ticket)return false;
        VerificationOffer offer{};offer.snapshot=s;if(!sequence.plannedVerification(s.session,s.ticket,offer.plan)||!offers_.publish(offer))return false;
        offered_={s.session,s.ticket,offer.plan.id,s.revision};ready_=false;return true;
    }
    // Service owner only. Freezes model and schedule before acknowledgement.
    bool prepare(WizardCaptureService& service,uint64_t now,const DeliveryPermit& permit){
        if(pending_.ticket){if(!prepared_.publish(pending_))return false;pending_={};return true;}
        VerificationOffer o{};if(!offers_.take(o))return false;
        if(!service.prepare(o.snapshot,o.plan,now,permit))return false;
        pending_={o.snapshot.session,o.snapshot.ticket,o.plan.id,o.snapshot.revision,service.preparedClicks()};
        if(prepared_.publish(pending_))pending_={};
        return true;
    }
    // Controller owner only. Service preparation cannot start anything.
    // Physical localReady and all sequence guards are still mandatory.
    bool authorize(PumpWizardSequence& sequence,uint64_t session,uint64_t ticket,bool localReady,uint64_t now,const CountSnapshot& count,const LocalGuards& guards){
        pollPrepared();const auto s=sequence.snapshot();
        if(s.kind==StageKind::Verification&&(!ready_||offered_.session!=session||offered_.ticket!=ticket||offered_.revision!=s.revision))return false;
        if(s.kind==StageKind::Verification&&preparedClicks_&&!sequence.prepareVolume(session,ticket,s.revision,preparedClicks_))return false;
        const bool ok=sequence.authorize(session,ticket,localReady,now,count,guards);if(ok)ready_=false;return ok;
    }
private:
    void pollPrepared(){VerificationPrepared v{};if(prepared_.take(v)&&v.session==offered_.session&&v.ticket==offered_.ticket&&v.planId==offered_.planId&&v.revision==offered_.revision){ready_=true;preparedClicks_=v.targetClicks;}}
    WizardSlot<VerificationOffer> offers_;WizardSlot<VerificationPrepared> prepared_;
    VerificationPrepared offered_{},pending_{};bool ready_=false;uint64_t preparedClicks_=0;
};
}
