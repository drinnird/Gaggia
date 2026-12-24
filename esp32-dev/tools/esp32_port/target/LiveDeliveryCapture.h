#pragma once
// Service-owned bounded evidence recorder. No output, calibration or storage
// authority. Reference volumes must be measured independently over the exact
// recorded timestamps; a completed capture alone is not calibration evidence.
#include "LiveTelemetry.h"
#include "DeliveryCalibration.h"
#include <memory>
#include <new>
namespace gaggia::target {
class LiveDeliveryCapture {
public:
    enum class State:uint8_t {Empty,Recording,Complete,Interrupted};
    static constexpr size_t Capacity=512;
    static constexpr uint64_t MinIntervalUs=50000,MaxGapUs=100000;
    State state()const{return state_;}
    uint32_t token()const{return token_;}uint64_t shot()const{return shot_;}
    size_t size()const{return size_;}CountSnapshot initial()const{return initial_;}
    CountSnapshot latest()const{return latest_;}
    const FlowEvidenceWindow* window(size_t i)const{return windows_&&i<size_?&windows_[i]:nullptr;}
    bool begin(uint64_t now,const LiveTelemetry& live){
        if(state_==State::Recording||token_==UINT32_MAX||!usable(now,live))return false;
        // Service task only. Allocate the bounded workspace at admission, not
        // in the controller, during sampling, or for ordinary shots.
        if(!windows_){windows_.reset(new(std::nothrow) FlowEvidenceWindow[Capacity]);if(!windows_)return false;}
        ++token_;shot_=live.shotId;initial_=latest_=live.deliveryCount;size_=0;state_=State::Recording;return true;
    }
    void observe(uint64_t now,const LiveTelemetry& live){
        if(state_!=State::Recording)return;
        const auto prior=latest();
        if(!usable(now,live)||live.shotId!=shot_||now<prior.timeUs||now-prior.timeUs>MaxGapUs){interrupt();return;}
        const auto c=live.deliveryCount;
        if(c.edgeRate!=prior.edgeRate||c.timeUs<prior.timeUs||c.total<prior.total){interrupt();return;}
        const auto elapsed=c.timeUs-prior.timeUs;
        if(elapsed<MinIntervalUs||live.pressure.time<prior.timeUs)return;
        if(elapsed>MaxGapUs||size_>=Capacity){interrupt();return;}
        const unsigned hz=c.edgeRate>60?c.edgeRate/2:c.edgeRate;
        const uint64_t bound=(elapsed*hz+999999)/1000000+1;
        if(c.total-prior.total>bound){interrupt();return;}
        windows_[size_++]={c,live.pressure};latest_=c;
    }
    bool finish(uint64_t now,const LiveTelemetry& live){
        observe(now,live);
        if(state_!=State::Recording||!size_)return false;
        state_=State::Complete;return true;
    }
    const FlowEvidenceWindow* windows()const{return windows_.get();}
    bool release(uint32_t token){if(state_!=State::Complete||token!=token_)return false;windows_.reset();state_=State::Empty;size_=0;return true;}
    void cancel(){if(state_==State::Recording||state_==State::Complete)interrupt();}
    // Exported or interrupted evidence may release its workspace without
    // resetting the monotonically increasing capture token.
    bool hasWorkspace()const{return bool(windows_);}
    static const char* label(State s){switch(s){case State::Recording:return "recording";case State::Complete:return "complete";case State::Interrupted:return "interrupted";default:return "empty";}}
private:
    void interrupt(){state_=State::Interrupted;windows_.reset();}
    static bool usable(uint64_t now,const LiveTelemetry& l){const auto c=l.deliveryCount;
        return l.committed&&displayFresh(now,l)&&l.shotRunning&&l.shotId&&l.view.mode==MachineMode::Brew&&!l.view.pressureHeld&&c.valid&&c.timeUs<=now&&now-c.timeUs<=MaxGapUs&&
            (c.edgeRate==50||c.edgeRate==60||c.edgeRate==100||c.edgeRate==120)&&displaySample(c.timeUs,l.pressure,l.pressureAge);
    }
    State state_=State::Empty;uint32_t token_=0;uint64_t shot_=0;size_t size_=0;CountSnapshot initial_{},latest_{};std::unique_ptr<FlowEvidenceWindow[]> windows_;
};
}
