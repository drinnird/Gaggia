#pragma once
// Single-owner, portable SHADOW controller. No physical actuator sink, no
// production limits, no brewing algorithm. A local selection is the only start.
#include "LocalInputs.h"
#include "ShadowPump.h"
#include "../control/ServicePrimitives.h"
namespace gaggia::target {
enum class SessionState { WaitRelease, Ready, Running, Drain, Faulted, Flash };
struct SessionInput {
    control::Sample temperature{}, pressure{};
    Selection selection=Selection::None;
    bool rawReleased=false, stop=false, completed=false;
    bool inputFault=false;
};
// Logical heater window; expiry is checked by an independent observer in host
// simulation. Not a physical timer and cannot qualify an output.
class ShadowHeater {
public:
    bool apply(const control::Grant& grant,uint64_t now,uint64_t onUntil){
        cancel();
        if(!grant.allowed||!grant.demand.heat||now<grant.issued||now>=grant.expires)return false;
        if(onUntil<=now)return false;
        end_=onUntil<grant.expires?onUntil:grant.expires;last_=now;on_=true;return true;
    }
    bool observe(uint64_t now) { if(on_&&(now<last_||now>=end_))cancel();last_=now;return on_; }
    void cancel(){on_=false;end_=0;}
private: bool on_=false;uint64_t end_=0,last_=0;
};
class SessionCoordinator {
public:
    explicit SessionCoordinator(control::Policy p):supervisor_(p),policy_(p){if(!p.valid())state_=SessionState::Faulted;}
    // A separate physical-release observation is required: Selection::None
    // alone also describes an unqualified held switch or conflicting switches.
    // Backend must serialize access with its ISR; these methods are not ISRs.
    template<class Pump> void tick(uint64_t now,const SessionInput& in,control::Demand demand,Pump& pump,uint64_t heatUntil){
        heater_.observe(now); pump.poll(now);
        if(haveTime_&&now<last_){fail(now,pump);return;} last_=now;haveTime_=true;
        const auto st=pump.stats();
        if(in.inputFault||st.fault!=ShadowFault::None||!policy_.valid()){fail(now,pump);return;}
        if(state_==SessionState::Flash){off(now,pump);return;}
        if(state_==SessionState::Faulted){off(now,pump);return;}
        if(in.stop){fail(now,pump);return;}
        if(state_==SessionState::Drain){off(now,pump);if(quiescent(pump)&&storage_.endMachine(true))state_=SessionState::WaitRelease;return;}
        control::Inputs inputs{in.temperature,in.pressure,false,st.rate!=0,false};
        if(state_==SessionState::WaitRelease||state_==SessionState::Ready){
            off(now,pump);
            if(in.rawReleased&&in.selection==Selection::None){
                state_=supervisor_.prepare(now,inputs)?SessionState::Ready:SessionState::WaitRelease;
                return;
            }
            if(state_!=SessionState::Ready||in.selection==Selection::None)return;
            // Never start a session in response to a completed request.
            if(in.completed||!storage_.beginMachine()){state_=SessionState::WaitRelease;return;}
            mode_=in.selection;state_=SessionState::Running;
        }
        if(state_!=SessionState::Running)return;
        if(in.completed||in.rawReleased||in.selection!=mode_){
            // End supervisor session explicitly. Fault remains latched if the
            // sensor or deadline failed on the same tick.
            supervisor_.step(now,inputs,{});off(now,pump);
            state_=supervisor_.fault()==control::Fault::None?SessionState::Drain:SessionState::Faulted;return;
        }
        inputs.localEnable=true;
        auto g=supervisor_.step(now,inputs,demand);
        if(!g.allowed){fail(now,pump);return;}
        // Preserve integer PSM semantics; reject implicit fractional rounding.
        if(std::floor(g.demand.pump)!=g.demand.pump||!pump.command(now,static_cast<unsigned>(g.demand.pump),g.expires-now)){fail(now,pump);return;}
        grant_=g;heater_.apply(g,now,heatUntil);
    }
    void requestSave(){storage_.requestSave();}
    template<class Pump> bool beginFlash(uint64_t now,bool rawReleased,bool safeToSuspend,const Pump& pump){
        if(!haveTime_||now!=last_||state_!=SessionState::Ready||!rawReleased||!quiescent(pump)||heater_.observe(now)||grant_.allowed)return false;
        if(!storage_.beginFlash(true,safeToSuspend,false))return false;
        state_=SessionState::Flash;return true;
    }
    bool endFlash(bool ioQuiescent,bool committed){if(state_!=SessionState::Flash||!storage_.endFlash(ioQuiescent,committed))return false;state_=SessionState::WaitRelease;return true;}
    SessionState state()const{return state_;}
    control::Access storageOwner()const{return storage_.owner();}
    bool heatAt(uint64_t now){return heater_.observe(now);}
    control::Demand demandAt(uint64_t now)const{return control::atTime(grant_,now);}
    control::Grant grant()const{return grant_;}
    Selection mode()const{return mode_;}
private:
    template<class Pump> bool quiescent(const Pump& pump)const{auto s=pump.stats();return !s.pending&&!s.logicalGate;}
    template<class Pump> void off(uint64_t now,Pump& pump){grant_={};heater_.cancel();pump.command(now,0,0);}
    template<class Pump> void fail(uint64_t now,Pump& pump){off(now,pump);state_=SessionState::Faulted;}
    control::Supervisor supervisor_; const control::Policy policy_; control::StorageArbiter storage_; ShadowHeater heater_;control::Grant grant_{};
    SessionState state_=SessionState::WaitRelease;Selection mode_=Selection::None;uint64_t last_=0;bool haveTime_=false;
};
}
