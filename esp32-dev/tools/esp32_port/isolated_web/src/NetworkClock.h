#pragma once
#include <cstdint>
namespace gaggia::webbench {
// Display/HTTPS-client preparation only. Never use wall time for control,
// watchdogs, sessions, brew elapsed times or safety deadlines.
struct ClockReading { enum State {Unavailable, Syncing, Synced, Holdover, Stale}; State state=Unavailable; int64_t utc=0; uint64_t ageSeconds=0; };
class NetworkClock {
public:
    // The pinned 32-bit-time SDK must not be used beyond the 2038 boundary.
    static constexpr int64_t Earliest=1735689600, Latest=2145916800;
    static constexpr uint64_t StaleAfterUs=7200000000ULL;
    static bool plausible(int64_t utc){return utc>=Earliest&&utc<Latest;}
    bool observe(uint64_t now,int64_t utc){
        if(!plausible(utc)||(valid_&&now<at_))return false;
        valid_=true;currentLink_=true;at_=now;utc_=utc;return true;
    }
    void networkLost(){currentLink_=false;}
    ClockReading read(uint64_t now,bool station)const{
        if(!valid_||now<at_)return {station?ClockReading::Syncing:ClockReading::Unavailable,0,0};
        const uint64_t age=now-at_,seconds=age/1000000;
        if(seconds>=uint64_t(Latest-utc_))return {};
        return {age>=StaleAfterUs?ClockReading::Stale:station&&currentLink_?ClockReading::Synced:ClockReading::Holdover,utc_+int64_t(seconds),seconds};
    }
    static const char* label(ClockReading::State state){
        switch(state){case ClockReading::Syncing:return "syncing";case ClockReading::Synced:return "synced";case ClockReading::Holdover:return "holdover";case ClockReading::Stale:return "stale";default:return "unavailable";}
    }
private: bool valid_=false,currentLink_=false;uint64_t at_=0;int64_t utc_=0;
};
}
