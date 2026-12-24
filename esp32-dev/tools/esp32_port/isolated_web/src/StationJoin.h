#pragma once
#include <cstdint>
namespace gaggia::webbench {
// Only the original 2.4 GHz ESP32 is permitted by this composition.
// Regional channel legality remains the responsibility of the SDK.
constexpr bool stationChannel24(unsigned channel){return channel>=1&&channel<=14;}
// All evidence is freshly obtained by the single radio owner, not the UI.
struct StationEvidence {
    bool associated=false, infoAvailable=false, exactSsid=false, supportedAuth=false;
    unsigned channel=0;
    bool hasAddress=false;
};
enum class JoinResult {Idle, Pending, Connected, Rejected, TimedOut};
class StationJoin {
public:
    static constexpr uint64_t TimeoutUs=20000000;
    bool begin(uint64_t now){
        if(active_||now>UINT64_MAX-TimeoutUs)return false;
        active_=true;started_=now;return true;
    }
    JoinResult poll(uint64_t now,const StationEvidence& e){
        if(!active_)return JoinResult::Idle;
        if(now<started_||now-started_>=TimeoutUs)return finish(JoinResult::TimedOut);
        if(!e.associated||!e.infoAvailable)return JoinResult::Pending;
        if(!e.exactSsid||!e.supportedAuth||!stationChannel24(e.channel))return finish(JoinResult::Rejected);
        return e.hasAddress?finish(JoinResult::Connected):JoinResult::Pending;
    }
    void cancel(){active_=false;}
    bool active()const{return active_;}
private:
    JoinResult finish(JoinResult result){active_=false;return result;}
    bool active_=false;uint64_t started_=0;
};
}
