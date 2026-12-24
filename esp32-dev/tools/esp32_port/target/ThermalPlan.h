#pragma once
#include "SessionCoordinator.h"
namespace gaggia::target {
// Machine configuration only. Plans logical outputs; never authorizes GPIO.
struct ThermalSettings {
    float brewTemp,steamTemp,maxSteamPressure,activeSteamPressure,passiveSteamPressure;
    unsigned pulseMs,mainDivider,brewDivider;
    bool brewDelta,dreamSteam;
    uint64_t steamTimeoutUs;
    float brewOffset=0;
    bool valid()const{return std::isfinite(brewOffset)&&brewOffset>=0&&brewOffset<=15&&std::isfinite(brewTemp)&&brewTemp>10&&std::isfinite(steamTemp)&&steamTemp>=brewTemp&&std::isfinite(maxSteamPressure)&&std::isfinite(activeSteamPressure)&&std::isfinite(passiveSteamPressure)&&activeSteamPressure>=0&&activeSteamPressure<passiveSteamPressure&&passiveSteamPressure<maxSteamPressure&&pulseMs&&pulseMs<=10000&&mainDivider&&mainDivider<=100&&brewDivider&&brewDivider<=100&&steamTimeoutUs;}
};
enum class ThermalMode {Off,Idle,Brew,Steam};
struct HeatPlan {bool valid=false,heat=false;unsigned pump=0;bool steamTimedOut=false;};
// Legacy hotWaterMode final demand, without its redundant ON-before-OFF write.
inline HeatPlan hotWaterPlan(float temperature){return std::isfinite(temperature)?HeatPlan{true,temperature<105.f,80,false}:HeatPlan{};}
class ThermalPlan {
public:
    explicit ThermalPlan(ThermalSettings s):s_(s),steamTarget_(s.steamTemp),brewDelta_(s.brewDelta){}
    float steamTarget()const{return steamTarget_;}
    bool brewDeltaEnabled()const{return brewDelta_;}
    // Only called by the controller owner while idle or before first tick.
    // The original configured steam ceiling and all other limits stay immutable.
    bool setUserPreferences(float steam,bool delta){
        if(fault_||!std::isfinite(steam)||steam<s_.brewTemp||steam>s_.steamTemp)return false;
        steamTarget_=steam;brewDelta_=delta;return true;
    }
    HeatPlan step(uint64_t now,ThermalMode mode,float temperature,float pressure,float pumpFlow,float overrideC=-1){
        if(fault_)return {};
        const float brewTemp=overrideC==-1?s_.brewTemp:overrideC;
        if(overrideC!=-1&&((mode!=ThermalMode::Idle&&mode!=ThermalMode::Brew)||!std::isfinite(brewTemp)||brewTemp<=10||brewTemp>s_.steamTemp))return fail();
        if(!s_.valid()||!std::isfinite(temperature)||!std::isfinite(pressure)||!std::isfinite(pumpFlow)||pumpFlow<0||(haveTime_&&now<last_)||unsigned(mode)>unsigned(ThermalMode::Steam)){fault_=true;return {};}
        haveTime_=true;last_=now;
        if((mode==ThermalMode::Idle||mode==ThermalMode::Brew)&&target_!=brewTemp){wave_=false;target_=brewTemp;}
        if(mode!=mode_){if(mode!=ThermalMode::Steam)steamLocked_=false;wave_=false;on_=false;steamSince_=now;mode_=mode;}
        if(mode==ThermalMode::Off){wave_=false;return {true,false,0,false};}
        if(mode==ThermalMode::Steam){
            if(pressure<=s_.passiveSteamPressure)steamSince_=now;
            if(now-steamSince_>=s_.steamTimeoutUs){steamLocked_=true;}
            if(steamLocked_)return {true,false,0,true};
            if(pressure>s_.maxSteamPressure||temperature>steamTarget_)return {true,false,0,false};
            return {true,temperature<steamTarget_,s_.dreamSteam&&pressure<s_.activeSteamPressure?3u:0u,false};
        }
        // Releasing steam clears the timeout only on an actual mode exit.
        steamLocked_=false;
        if(mode==ThermalMode::Brew){
            if(temperature<=brewTemp-5)return steady(true);
            float offset=0;
            if(brewDelta_){const float delta=brewTemp*(pumpFlow<1?pumpFlow/7.f:pumpFlow/5.f);
                if(!std::isfinite(delta))return fail();
                if(delta>0){const float frac=std::fmin(1.f,std::fabs((temperature-brewTemp)/delta));offset=std::fmin(delta,std::fmax(0.f,std::round(delta-delta*frac)));}
            }
            if(!std::isfinite(brewTemp+offset))return fail();
            if(temperature<=brewTemp+offset)return pulse(now,s_.pulseMs,s_.mainDivider,s_.brewDivider,true);
            return steady(false);
        }
        if(temperature<=brewTemp-10)return steady(true);
        if(temperature>=brewTemp)return steady(false);
        const unsigned low=s_.pulseMs/s_.mainDivider;
        const float frac=std::fmin(1.f,std::fmax(0.f,(temperature-(brewTemp-10))/10.f));
        const unsigned power=static_cast<unsigned>(std::round(float(s_.pulseMs)+(float(low)-float(s_.pulseMs))*frac));
        if(temperature<=brewTemp-5)return pulse(now,power,1,s_.mainDivider,false);
        return pulse(now,power,s_.brewDivider,s_.brewDivider,false);
    }
private:
    HeatPlan steady(bool on){wave_=false;on_=on;return {true,on,0,false};}
    HeatPlan fail(){fault_=true;return {};}
    HeatPlan pulse(uint64_t now,unsigned length,unsigned f1,unsigned f2,bool brew){
        // Legacy strict elapsed-ms > threshold implies +1 ms. Preserve duty
        // intervals, but reset to OFF on entry and never replay missed toggles.
        const uint64_t longUs=(uint64_t(length)*f1+1)*1000,shortUs=(uint64_t(length/f2)+1)*1000;
        const uint64_t onUs=brew?longUs:shortUs,offUs=brew?shortUs:longUs;
        if(!wave_){wave_=true;on_=false;waveAt_=now;}
        else if(now-waveAt_>=(on_?onUs:offUs)){on_=!on_;waveAt_=now;}
        return {true,on_,0,false};
    }
    const ThermalSettings s_;float steamTarget_;bool brewDelta_;float target_=-1;ThermalMode mode_=ThermalMode::Off;uint64_t last_=0,waveAt_=0,steamSince_=0;bool haveTime_=false,wave_=false,on_=false,fault_=false,steamLocked_=false;
};
// Routine refill, not a water-level detector. A bounded normal timeout is
// a completion reason, not evidence that a boiler is full. A separately
// qualified maintenance priming procedure is needed for an emptied boiler.
struct FillSettings {uint64_t waitUs,timeoutUs,settleUs;float skipTemp,maxPressure;bool valid()const{return waitUs&&settleUs&&timeoutUs>settleUs&&timeoutUs-settleUs>waitUs&&std::isfinite(skipTemp)&&skipTemp>0&&std::isfinite(maxPressure)&&maxPressure>0;}};
enum class FillState {Waiting,Filling,Complete,Fault};
enum class FillEnd {None,Warm,Stable,Timed};
struct FillPlan {FillState state=FillState::Waiting;unsigned pump=0;bool valve=false;FillEnd reason=FillEnd::None;};
class StartupFill {
public:
    StartupFill(FillSettings s,control::Policy p):s_(s),policy_(p){}
    FillPlan tick(uint64_t now,control::Sample temperature,control::Sample pressure,bool released,bool home,bool line,bool authorized=true){
        if(state_==FillState::Fault||state_==FillState::Complete)return {state_,0,false,reason_};
        if(!s_.valid()||!policy_.valid()||(started_&&now<last_))return fault();
        started_=true;last_=now;
        const bool healthy=control::usable(temperature,now,policy_.maxTempAge,policy_.minTemperature,policy_.maxTemperature)&&control::usable(pressure,now,policy_.maxPressureAge,policy_.minPressure,policy_.maxPressure)&&pressure.value<=s_.maxPressure;
        if(state_==FillState::Filling&&!healthy)return fault();
        if(state_==FillState::Filling&&!line)return fault();
        // A local switch during routine fill cancels the current pulse train.
        // Wait for actual release, then allow remaining refill time only. A
        // held switch never consumes fill time and cannot reset the budget.
        if(state_==FillState::Filling&&!home)return fault();
        if(!healthy||!released||!home||!line){
            if(eligible_&&everFilling_){const auto elapsed=now-start_;used_=elapsed>=s_.timeoutUs-used_?s_.timeoutUs:used_+elapsed;}
            eligible_=false;state_=FillState::Waiting;return {state_,0,false};
        }
        if(temperature.value>s_.skipTemp)return finish(FillEnd::Warm);
        if(!authorized){eligible_=false;return {state_,0,false};}
        if(!eligible_){eligible_=true;start_=now;}
        const auto elapsed=now-start_;
        if(elapsed>=s_.timeoutUs-used_)return finish(FillEnd::Timed);
        if(!everFilling_&&elapsed<s_.waitUs)return {state_,0,false};
        if(state_==FillState::Waiting){state_=FillState::Filling;everFilling_=true;fillAt_=now;previous_=pressure;return {state_,35,true};}
        if(pressure.time<previous_.time||(pressure.time==previous_.time&&pressure.value!=previous_.value))return fault();
        if(pressure.time>previous_.time){const float delta=previous_.value-pressure.value;previous_=pressure;
            // Match the legacy strict > start+1s and stable delta. No minimum
            // rise or extra consecutive-sample requirement.
            if(now-fillAt_>s_.settleUs&&delta>-.02f&&delta<.001f)return finish(FillEnd::Stable);
        }
        return {state_,35,true};
    }
private:
    FillPlan finish(FillEnd why){state_=FillState::Complete;reason_=why;return {state_,0,false,why};}
    FillPlan fault(){state_=FillState::Fault;return {state_,0,false};}
    const FillSettings s_;const control::Policy policy_;FillState state_=FillState::Waiting;FillEnd reason_=FillEnd::None;bool started_=false,eligible_=false,everFilling_=false;uint64_t start_=0,last_=0,fillAt_=0,used_=0;control::Sample previous_{};
};
}
