#pragma once
#include <cstdint>
#include <cmath>
#include "../control/ControlPrimitives.h"
namespace gaggia::target {
// Input-only switch interpretation: a held switch at boot cannot authorize
// a mode. Two-switch layout supports legacy brew+steam hot water after boot.
// The optional third-input layout retains its previous conflict handling.
// Actual operating-state policy belongs to the controller, not this decoder.
enum class Selection : uint8_t { None, Brew, Steam, HotWater };
enum class SwitchLayout : uint8_t { BrewSteam, BrewSteamWater };
// Power is not a GPIO mode input. Keep GPIO4 optional for other machines.
constexpr unsigned switchMask(SwitchLayout layout,bool brew,bool steam,bool water){
    return (brew?1u:0u)|(steam?2u:0u)|((layout==SwitchLayout::BrewSteamWater&&water)?4u:0u);
}
enum class ReleaseNotice : uint8_t { None, Brew, Steam, Both, Water, All, ShotComplete, StartFill, ReleaseForFill };
constexpr ReleaseNotice releaseNotice(unsigned mask,bool shotComplete){
    return mask==0?ReleaseNotice::None:mask==1?(shotComplete?ReleaseNotice::ShotComplete:ReleaseNotice::Brew):mask==2?ReleaseNotice::Steam:mask==3?ReleaseNotice::Both:mask==4?ReleaseNotice::Water:ReleaseNotice::All;
}
inline const char* noticeText(ReleaseNotice n){
    switch(n){case ReleaseNotice::Brew:return "Turn brew switch OFF";case ReleaseNotice::Steam:return "Turn steam switch OFF";case ReleaseNotice::Both:return "Turn both switches OFF";case ReleaseNotice::Water:return "Turn water switch OFF";case ReleaseNotice::All:return "Turn all switches OFF";case ReleaseNotice::ShotComplete:return "Shot complete - brew OFF";case ReleaseNotice::StartFill:return "Fill tank; turn brew switch ON";case ReleaseNotice::ReleaseForFill:return "Turn brew switch OFF to fill";default:return "";}
}
class LocalInputs {
public:
    explicit LocalInputs(uint64_t debounceUs,SwitchLayout layout=SwitchLayout::BrewSteam):duration_(debounceUs),layout_(layout){}
    Selection sample(uint64_t now,bool brew,bool steam,bool water){
        if(!duration_ || (haveTime_&&now<last_)){clockFault_=true;return clear();}
        last_=now;haveTime_=true;
        if(clockFault_)return clear();
        const unsigned mask=switchMask(layout_,brew,steam,water);
        if(layout_==SwitchLayout::BrewSteam){
            if(mask!=candidate_||!candidateValid_){candidate_=mask;since_=now;candidateValid_=true;clear();}
            if(!mask){if(now-since_>=duration_)released_=true;return clear();}
            if(!released_||now-since_<duration_)return clear();
            activeMask_=mask;active_=mask==1?Selection::Brew:mask==2?Selection::Steam:Selection::HotWater;
            return active_;
        }
        if(mask!=0&&mask!=1&&mask!=2&&mask!=4){released_=false;candidateValid_=false;candidate_=0;since_=now;return clear();}
        if(mask!=candidate_||!candidateValid_){candidate_=mask;since_=now;candidateValid_=true;}
        if(!mask){if(now-since_>=duration_)released_=true;return clear();}
        if(active_!=Selection::None && mask!=activeMask_){released_=false;return clear();}
        if(active_!=Selection::None)return active_;
        if(!released_||now-since_<duration_)return clear();
        released_=false;activeMask_=mask;
        active_=mask==1?Selection::Brew:mask==2?Selection::Steam:Selection::HotWater;
        return active_;
    }
    bool clockFault()const{return clockFault_;}
private:
    Selection clear(){active_=Selection::None;activeMask_=0;return active_;}
    const uint64_t duration_;
    const SwitchLayout layout_;
    uint64_t last_=0,since_=0;
    unsigned candidate_=0,activeMask_=0;
    bool haveTime_=false,clockFault_=false,released_=false,candidateValid_=false;
    Selection active_=Selection::None;
};
// Value-only mailbox payload: valid or invalid samples must both be published.
// Sequence zero is reserved; one monotonic sequence per producer lifetime.
struct SamplePublication { uint64_t sequence=0; control::Sample sample{}; };
class SampleReceiver {
public:
    control::Sample consume(uint64_t now,const SamplePublication& pub){
        if(fault_)return {};
        if((haveTime_&&now<lastNow_) || !pub.sequence || pub.sequence<lastSequence_){fault_=true;return {};}
        lastNow_=now;haveTime_=true;
        if(pub.sequence==lastSequence_)return accepted_;
        lastSequence_=pub.sequence;
        if(pub.sample.valid && (pub.sample.time>now || (haveSampleTime_&&pub.sample.time<lastSampleTime_))){fault_=true;return {};}
        if(pub.sample.valid){lastSampleTime_=pub.sample.time;haveSampleTime_=true;}
        if(pub.sample.valid&&std::isfinite(pub.sample.value)&&pub.sample.failure==control::SampleFailure::None)accepted_=pub.sample;
        else if(!pub.sample.valid&&pub.sample.failure==control::SampleFailure::Transport&&pub.sample.time<=now&&(!haveSampleTime_||pub.sample.time>=lastSampleTime_))accepted_=pub.sample;
        else accepted_={};
        return accepted_;
    }
    bool fault()const{return fault_;}
private:
    bool fault_=false,haveTime_=false,haveSampleTime_=false;
    uint64_t lastNow_=0,lastSequence_=0,lastSampleTime_=0;
    control::Sample accepted_{};
};
}
