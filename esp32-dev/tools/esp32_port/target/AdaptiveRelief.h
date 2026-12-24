#pragma once
#include <cstdint>
#include <cmath>
namespace gaggia::target {
// Shared adaptive relief status and diagnostics. The legacy idle timer is removed.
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

// Adaptive pressure relief only; no legacy periodic idle relief.
// Pressure in calibrated gauge bar. All upper limits require hydraulic review.
struct AdaptiveReliefSettings {
    bool enabled=false;
    float routineBar=0, closeBar=0, guardBar=0, guardClearBar=0, maxVentTemp=0, readyBand=0;
    uint64_t readyHoldUs=0, pulseUs=0, settleUs=0;
    unsigned maxAttempts=0;
    uint64_t warningUs=3000000; // routine advisory only; guard never waits
    bool valid(float target,float independentMax)const{
        if(!enabled)return true;
        return std::isfinite(routineBar)&&std::isfinite(closeBar)&&std::isfinite(guardBar)&&std::isfinite(guardClearBar)&&
          std::isfinite(maxVentTemp)&&std::isfinite(readyBand)&&std::isfinite(target)&&std::isfinite(independentMax)&&
          closeBar>=0&&closeBar<routineBar&&routineBar<=guardClearBar&&guardClearBar<guardBar&&guardBar<independentMax&&
          maxVentTemp>0&&maxVentTemp<=100&&readyBand>=0&&readyBand<target&&readyHoldUs&&pulseUs&&settleUs&&maxAttempts&&warningUs<=3000000;
    }
};
class AdaptiveRelief {
public:
    explicit AdaptiveRelief(AdaptiveReliefSettings s):s_(s){}
    // Cancel rather than forget a failed attempt or an outstanding guard.
    void cancel(uint64_t now){if(active_)end(now);ready_=false;near_=false;warning_=false;}
    ReliefDiagnostics diagnostics()const{return diag_;}
    ReliefView step(uint64_t now,bool idle,bool released,float raw,float filtered,float temperature,float target,float independentMax,uint64_t sampleTime,float brewOffset=0){
        if(!s_.enabled)return {};
        if(inputInvalid_)return status();
        if(!s_.valid(target,independentMax)||!std::isfinite(raw)||!std::isfinite(filtered)||!std::isfinite(temperature)||sampleTime>now||(haveTime_&&now<last_)){
            cancel(haveTime_&&now<last_?last_:now);inputInvalid_=true;return status();
        }
        haveTime_=true;last_=now;
        // A changed idle target must earn a new readiness hold. Preserve any
        // active bounded pulse, independent pressure guard, and retry budgets.
        if(target!=target_){ready_=false;near_=false;warning_=false;target_=target;}
        if(idle&&raw>=s_.guardBar)guard_=true; // raw pressure, not delayed filter or temperature readiness
        // A low observation made after a pulse may clear budgets; a replayed
        // sample from before the pulse cannot. No inference about valve position.
        const bool postPulse=!settling_||sampleTime>ended_;
        if(!active_&&postPulse){
            if(raw<=s_.guardClearBar&&filtered<=s_.guardClearBar){guard_=false;guardAttempts_=0;guardExhausted_=false;}
            if(raw<s_.routineBar&&filtered<s_.routineBar){
                if(routineAttempts_||routineExhausted_)++diag_.lowPressureRecoveries;
                routineExhausted_=false;routineAttempts_=0;
            }
        }
        if(!idle||!released){cancel(now);return status();}
        if(temperature>=target-s_.readyBand){if(!near_){near_=true;nearAt_=now;}if(now-nearAt_>=s_.readyHoldUs)ready_=true;}
        else if(!ready_)near_=false;
        // Normal adaptive relief follows the Blackpill's offset-corrected
        // brew temperature. The existing high-pressure guard retains its raw
        // discharge limit. Readiness still uses the raw sensor and raw target.
        const bool ventable=(guard_?temperature:temperature-brewOffset)<s_.maxVentTemp;
        if(active_){
            // A fresh low raw reading (including a manual vent) ends the
            // current request immediately, even if smoothing is still high.
            if(!ventable||raw<=s_.closeBar||now-start_>=s_.pulseUs){end(now);return status();}
            auto v=status();v.active=true;v.remainingUs=s_.pulseUs-(now-start_);return v;
        }
        // No repeated pulses without an observation/settling interval.
        if(settling_&&(now-ended_<s_.settleUs||sampleTime<=ended_))return status();
        settling_=false;
        const bool requested=guard_||(ready_&&raw>=s_.routineBar&&filtered>=s_.routineBar);
        if(!requested||!ventable||raw<=s_.closeBar){warning_=false;return status();}
        // Routine countdown is cancellable; never delay the raw-pressure guard.
        if(guard_)warning_=false;
        else if(!routineExhausted_&&routineAttempts_<s_.maxAttempts&&s_.warningUs){
            if(!warning_){warning_=true;warningAt_=now;}
            const auto elapsed=now-warningAt_;
            if(elapsed<s_.warningUs){auto v=status();v.countdown=int((s_.warningUs-elapsed+999999)/1000000);return v;}
            warning_=false;
        }
        // A routine advisory must not consume the guard's separate bounded
        // budget. Escalation never extends an already active pulse.
        if(guard_){
            if(guardExhausted_)return status();
            if(guardAttempts_>=s_.maxAttempts){guardExhausted_=true;++diag_.guardExhaustions;return status();}
            ++guardAttempts_;++diag_.guardStarts;
        }else{
            if(routineExhausted_)return status();
            if(routineAttempts_>=s_.maxAttempts){routineExhausted_=true;++diag_.routineExhaustions;return status();}
            ++routineAttempts_;++diag_.routineStarts;
        }
        active_=true;start_=now;
        auto v=status();v.active=true;v.remainingUs=s_.pulseUs;return v;
    }
private:
    ReliefView status()const{ReliefView v;v.inhibitHeat=guard_;v.highIdlePressure=guard_;v.routineExhausted=routineExhausted_;v.guardExhausted=guardExhausted_;v.inputInvalid=inputInvalid_;return v;}
    void end(uint64_t now){active_=false;settling_=true;ended_=now;}
    const AdaptiveReliefSettings s_;float target_=-1;uint64_t last_=0,nearAt_=0,start_=0,ended_=0,warningAt_=0;
    unsigned routineAttempts_=0,guardAttempts_=0;
    ReliefDiagnostics diag_{};
    bool haveTime_=false,ready_=false,near_=false,active_=false,settling_=false,warning_=false,guard_=false,routineExhausted_=false,guardExhausted_=false,inputInvalid_=false;
};
}
