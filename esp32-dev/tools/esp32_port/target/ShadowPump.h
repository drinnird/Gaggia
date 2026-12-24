#pragma once
#include "../psm/TimingInline.h"
// Review candidate. The gate is a software observation only. No actuator sink.
// All calls must be serialized by one owner or an external critical section.
#include "../psm/PumpTimingModel.h"
#include "LinePhase.h"
namespace gaggia::target {
enum class ShadowFault { None, Clock, AlarmArm, AlarmLate, UnexpectedAlarm, Model, PhaseLost };
struct ShadowStats {
    uint64_t arms=0, callbacks=0, maxLateUs=0, activations=0;
    unsigned rate=0;
    bool pending=false, logicalGate=false;
    ShadowFault fault=ShadowFault::None;
    simulation::Fault modelFault=simulation::Fault::None;
    uint64_t leaseSkipped=0;
};
class ShadowPump {
public:
    // A separate acknowledgement is required for every hardware alarm.
    // A new arm is not allowed to overwrite a pending callback, even after OFF.
    GAGGIA_TIMING_INLINE bool reset(uint64_t now) {
        if(pending_ || (haveTime_ && now<last_)) return false;
        *this=ShadowPump{}; haveTime_=true; last_=now; return true;
    }
    GAGGIA_TIMING_INLINE void poll(uint64_t now) {
        if(haveTime_ && now<last_) { trip(ShadowFault::Clock); return; }
        haveTime_=true; last_=now;
        if(rate_) {
            model_.advance(now);
            if(model_.fault()!=simulation::Fault::None) trip(ShadowFault::Model);
            else if(phase_.overdue(now)) trip(ShadowFault::PhaseLost);
        }
        // A 250 us grace is a DIAGNOSTIC threshold only; not qualified gate jitter.
        if(pending_ && now>deadline_ && now-deadline_>250) trip(ShadowFault::AlarmLate);
    }
    GAGGIA_TIMING_INLINE bool command(uint64_t now,unsigned demand,uint64_t leaseUs) {
        poll(now);
        if(!demand) { if(rate_)model_.stop(last_); return fault_==ShadowFault::None; }
        if(fault_!=ShadowFault::None||!rate_||demand>100||!leaseUs||leaseUs>30000) {
            if(rate_)model_.stop(last_);
            return false;
        }
        if(!model_.authorize(now,leaseUs)||!model_.command(now,demand)){
            model_.stop(last_);return false;
        }
        return true;
    }
    // Installed/cleared only by the machine transaction under the timing mux.
    // Count cap blocks further accepted pulse arms, including a race between
    // controller capture and commit. A cap never grants output authority.
    GAGGIA_TIMING_INLINE void setCountCeiling(uint64_t n){countCeiling_=n;}
    template<class Arm> GAGGIA_TIMING_INLINE void edge(uint64_t now,Arm&& arm) {
        poll(now);
        if(fault_!=ShadowFault::None) return;
        if(!rate_) {
            const auto q=qualifier_.edge(now);
            if(q && simulation::timingFor(q,timing_) && model_.configure(q,now) && phase_.begin(now,timing_.nominalUs))rate_=q;
            return;
        }
        // An early noise event while a real timer is pending cannot rearm it.
        // A valid following edge must be later than the expiry deadline.
        if(pending_||!phase_.accepts(now))return;
        if(!phase_.commit(now)){trip(ShadowFault::PhaseLost);return;}
        if(countCeiling_&&model_.totalCount()>=countCeiling_)model_.stop(now);
        auto next=model_;
        const auto d=next.edge(now);
        if(d.leaseSkipped)++leaseSkipped_;
        if(d.gate) {
            // Do not commit a counted decision until the alarm backend accepted it.
            if(!arm(timing_.gateUs)) { model_.edge(now,false); trip(ShadowFault::AlarmArm); return; }
            deadline_=now+timing_.gateUs; generation_=d.generation;
            pending_=true; ++arms_;
        }
        model_=next;
        if(model_.fault()!=simulation::Fault::None)trip(ShadowFault::Model);
    }
    GAGGIA_TIMING_INLINE void expired(uint64_t now) {
        poll(now);
        if(!pending_) { trip(ShadowFault::UnexpectedAlarm); return; }
        pending_=false; ++callbacks_;
        // An early or regressing callback is not evidence of correct timing.
        if(now<deadline_) { trip(ShadowFault::UnexpectedAlarm); return; }
        const auto late=now-deadline_;
        if(late>maxLate_)maxLate_=late;
        model_.timerExpired(now,generation_);
    }
    GAGGIA_TIMING_INLINE ShadowStats stats() const {
        return {arms_,callbacks_,maxLate_,model_.totalCount(),rate_,pending_,model_.gate(),fault_,model_.fault(),leaseSkipped_};
    }
    GAGGIA_TIMING_INLINE uint64_t takeCount(){return model_.takeCount();}
private:
    GAGGIA_TIMING_INLINE void trip(ShadowFault f){if(fault_==ShadowFault::None)fault_=f;if(rate_)model_.stop(last_);}
    LinePhase phase_;
    simulation::FrequencyQualifier qualifier_;
    simulation::PumpTimingModel model_;
    simulation::LineTiming timing_{};
    bool haveTime_=false,pending_=false;
    uint64_t last_=0,deadline_=0,generation_=0,arms_=0,callbacks_=0,maxLate_=0,leaseSkipped_=0;
    unsigned rate_=0;uint64_t countCeiling_=0;
    ShadowFault fault_=ShadowFault::None;
};
}
