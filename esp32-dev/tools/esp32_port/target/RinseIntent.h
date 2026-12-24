#pragma once
// Local rinse lifecycle contract only: no demand, heater, GPIO or pump API.
// The controller must independently qualify all hydraulic/thermal limits.
#include "ShotTrace.h"
namespace gaggia::target {
struct RinseObservation {bool healthy=false,brew=false,steam=false;Selection selection=Selection::None;};
class RinseIntent {
public:
    RinseState state()const{return state_;} uint64_t retainedShot()const{return shot_;}
    // A completed trace is mandatory; preparation alone cannot start flow.
    bool prepare(uint64_t now,uint64_t context,const TraceSummary& trace,const RinseObservation& in){
        return prepare(now,context,trace.id,trace.end,in);
    }
    bool prepare(uint64_t now,uint64_t context,uint64_t shot,ShotEnd end,const RinseObservation& in){
        if(state_!=RinseState::Disarmed||!context||context<=lastContext_||!shot||(end!=ShotEnd::ProfileComplete&&end!=ShotEnd::SwitchReleased)||!released(in)||!in.healthy)return false;
        lastContext_=context;shot_=shot;last_=now;resumeAfterRelease_=false;state_=RinseState::Prepared;return true;
    }
    // Raw switch release wins immediately. A debounced brew selection is
    // required to enter Active; any conflicting mode cancels the request.
    // This returns lifecycle state, NOT permission to actuate.
    RinseState observe(uint64_t now,const RinseObservation& in,uint64_t currentShot){
        if(state_==RinseState::Disarmed)return state_;
        if(now<last_||!in.healthy||currentShot!=shot_||in.steam||in.selection==Selection::Steam||in.selection==Selection::HotWater){invalidate();return state_;}
        last_=now;
        if(state_==RinseState::ReleaseRequired){if(released(in)){state_=resumeAfterRelease_?RinseState::Prepared:RinseState::Disarmed;resumeAfterRelease_=false;}return state_;}
        if(state_==RinseState::Prepared){if(in.brew&&in.selection==Selection::Brew)state_=RinseState::Active;else if(!in.brew&&in.selection!=Selection::None)state_=RinseState::ReleaseRequired;}
        else if(!in.brew||in.selection!=Selection::Brew){
            // A normal raw release withdraws demand immediately. If the
            // debouncer still reports Brew, wait for fully released inputs
            // before another rinse; a bounced switch cannot restart it.
            if(!in.brew){state_=released(in)?RinseState::Prepared:RinseState::ReleaseRequired;resumeAfterRelease_=!released(in);}
            else invalidate();
        }
        return state_;
    }
    bool home(const RinseObservation& in){if(state_!=RinseState::Prepared||!released(in))return false;state_=RinseState::Disarmed;return true;}
    void invalidate(){resumeAfterRelease_=false;if(state_!=RinseState::Disarmed)state_=RinseState::ReleaseRequired;}
private:
    static bool released(const RinseObservation& in){return !in.brew&&!in.steam&&in.selection==Selection::None;}
    RinseState state_=RinseState::Disarmed;uint64_t shot_=0,last_=0,lastContext_=0;bool resumeAfterRelease_=false;
};
}
