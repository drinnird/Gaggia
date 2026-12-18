#pragma once
#include <cstdint>
#include <cmath>
namespace gaggia::target {
// Legacy SYS_PRESSURE_IDLE and HEALTHCHECK_EVERY. A logical planner only.
// All actuator authorization and sensor validation remain with MachineShadow.
// Diagnostic counters are RAM-only, not proof of valve motion or manual venting.
struct ReliefDiagnostics {
    uint64_t routineStarts=0, guardStarts=0, routineExhaustions=0, guardExhaustions=0, lowPressureRecoveries=0;
};
struct ReliefView {
    bool active=false; int countdown=-1; bool inhibitHeat=false, highIdlePressure=false;
    uint64_t remainingUs=0;
    bool routineExhausted=false, guardExhausted=false, inputInvalid=false;
};
class IdleRelief {
public:
    static constexpr uint64_t interval=30000000;
    ReliefView step(uint64_t now,bool eligible,float smoothedPressure,float temperature){
        if(!eligible||!std::isfinite(smoothedPressure)||!std::isfinite(temperature)||!armed_||now<last_){reset(now);return {};}
        last_=now;
        const bool high=smoothedPressure>=.7f&&temperature<100.f;
        if(active_){if(high)return {true,-1};reset(now);return {};}
        if(now>=due_){if(high){active_=true;return {true,-1};}reset(now);return {};}
        const uint64_t left=due_-now;
        if(high&&left<=3500000&&left>=500000)return {false,int(left/1000000)};
        return {};
    }
    void reset(uint64_t now){last_=now;active_=false;armed_=now<=UINT64_MAX-interval;due_=armed_?now+interval:0;}
private:
    uint64_t due_=0,last_=0;bool armed_=false,active_=false;
};
}
