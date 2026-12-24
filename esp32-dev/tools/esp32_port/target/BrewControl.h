#pragma once
#include "ShotEstimator.h"
#include "SessionCoordinator.h"
#include "AutoStopPolicy.h"
namespace gaggia::target {
// Fixed trusted command, supplied by a future qualified legacy phase engine.
// Not a profile importer or a production calibration. No physical sink.
struct BrewCommand {
    PredictivePhase phase{};float target=0,restriction=0,stopWeight=0;
    bool valid()const{return phase.valid()&&std::isfinite(target)&&target>=0&&std::isfinite(restriction)&&(restriction>=0||restriction==-1)&&std::isfinite(stopWeight)&&stopWeight>=0;}
};
// One-owner integration of sensor/line snapshots, per-shot estimator, pump
// regulation and the existing session authorization. Non-brew modes denied
// by this component; their controllers will be separate.
class BrewControl {
public:
    BrewControl(control::Policy policy,PumpCalibration calibration,uint64_t flowPeriod,uint64_t maxFlowInterval):
        session_(policy),policy_(policy),pump_(calibration),estimate_(maxFlowInterval,policy.maxPressureAge),period_(flowPeriod){}
    // Single owner, one-shot selection. A new target cannot change a running pull.
    bool armStop(AutoStopMode mode,uint32_t value,AutoStopLimits limits){
        if(session_.state()!=SessionState::Ready||active_)return false;
        AutoStopPolicy validator;
        if(!validator.begin(1,0,mode,value,limits))return false;
        if(mode==AutoStopMode::Volume&&(!period_||limits.maxEvidenceAgeUs<period_||period_>UINT64_MAX-policy_.maxControlGap))return false;
        armedMode_=mode;armedValue_=value;armedLimits_=limits;return true;
    }
    template<class Pump> void tick(uint64_t now,SessionInput input,const BrewCommand& requested,Pump& backend){
        BrewCommand command=requested;
        tickWith(now,input,command,backend,[](const ShotEstimate&,BrewCommand&,bool&){return true;});
    }
    template<class Pump,class Next> void tickWith(uint64_t now,SessionInput input,BrewCommand& requested,Pump& backend,Next next){
        backend.poll(now);
        auto st=backend.stats();const CountSnapshot count{now,st.activations,st.rate!=0&&st.fault==ShadowFault::None,st.rate};
        // Only a known pressure transport miss may reuse the last measured
        // pressure, with its ORIGINAL time and the same qualified freshness
        // limit. No fallback at startup or for unknown/integrity faults.
        // Track degradation separately; never publish a fabricated sample.
        pressureHeld_=false;
        if(control::usable(input.pressure,now,policy_.maxPressureAge,policy_.minPressure,policy_.maxPressure))lastPressure_=input.pressure;
        else if(active_&&!input.pressure.valid&&input.pressure.failure==control::SampleFailure::Transport&&input.pressure.time<=now&&input.pressure.time>=lastPressure_.time&&control::usable(lastPressure_,now,policy_.maxPressureAge,policy_.minPressure,policy_.maxPressure)){
            input.pressure=lastPressure_;pressureHeld_=true;
        }else lastPressure_={};
        // Start only after a ready, locally selected brew. Snapshot global stop
        // weight at session start; phase target/restriction may change later.
        if(session_.state()==SessionState::Ready&&input.selection==Selection::Brew&&!input.rawReleased&&!input.stop&&!input.completed){
            if(!requested.valid()||!period_||!count.valid||!pump_.bindDetectedRate(count.edgeRate)||!estimate_.begin(count,input.pressure,pump_)||!schedule_.start(now,period_))input.inputFault=true;
            else {
                active_=true;completedEstimate_={};stopWeight_=requested.stopWeight;
                activeMode_=armedMode_;armedMode_=AutoStopMode::None;
                if(shot_==UINT64_MAX||!autoStop_.begin(++shot_,now,activeMode_,armedValue_,armedLimits_))input.inputFault=true;
                armedValue_=0;started_=now;
            }
        }
        control::Demand demand{};
        // Brew-only owner: normal switch transition ends this extraction.
        // Do not classify steam/hot water as a machine fault.
        if(input.selection!=Selection::None&&input.selection!=Selection::Brew&&!active_)input.selection=Selection::None;
        if(active_&&input.selection==Selection::Brew&&!input.rawReleased&&!input.stop&&!input.completed&&!input.inputFault){
            if(!requested.valid()||requested.stopWeight!=stopWeight_||!control::usable(input.pressure,now,policy_.maxPressureAge,policy_.minPressure,policy_.maxPressure)||!estimate_.pressure(input.pressure,pump_))input.inputFault=true;
            else {
                auto release=schedule_.poll(now);
                if(release.error||(release.due&&!estimate_.flow(count,pump_,requested.phase)))input.inputFault=true;
                else {
                    auto e=estimate_.estimate();
                    const auto stamp=estimate_.flowStamp();
                    const auto result=autoStop_.observe({shot_,now,stamp,e.water,e.valid&&stamp!=0});
                    // The first flow interval needs time to exist. After that,
                    // unavailable/invalid evidence fails closed, never silently
                    // changes the user's selected stop mode.
                    if(result==AutoStopResult::Invalid||(result==AutoStopResult::Unavailable&&(stamp||now-started_>=period_+policy_.maxControlGap)))input.inputFault=true;
                    else if(result==AutoStopResult::Reached||(stopWeight_>0&&e.weight>=stopWeight_))input.completed=true;
                    else if(!next(e,requested,input.completed)||(!input.completed&&(!requested.valid()||requested.stopWeight!=stopWeight_)))input.inputFault=true;
                    else if(!input.completed){
                        auto d=requested.phase.pressureMode?pump_.pressure(requested.target,requested.restriction,e.pressure,e.flow,e.pressureSpeed):pump_.flow(requested.target,requested.restriction,e.pressure,e.flow,e.pressureSpeed);
                        if(!d.valid)input.inputFault=true;else {demand.pump=static_cast<float>(d.percent);demand.valve=true;}
                    }
                }
            }
        }
        session_.tick(now,input,demand,backend,now); // no heater authorization here
        if(active_&&session_.state()!=SessionState::Running){
            completedEstimate_=session_.state()==SessionState::Drain?estimate_.estimate():ShotEstimate{};
            active_=false;estimate_.end();autoStop_.end(shot_);
        }
    }
    template<class Pump> void abort(uint64_t now,Pump& backend){SessionInput fault{};fault.inputFault=true;session_.tick(now,fault,{},backend,now);active_=false;completedEstimate_={};estimate_.end();autoStop_.end(shot_);}
    AutoStopMode armedStopMode()const{return armedMode_;}
    uint32_t armedStopValue()const{return armedValue_;}
    bool pressureHeld()const{return pressureHeld_;}
    uint64_t maxPlanningUs()const{return policy_.maxControlGap;}
    bool installDeliveryCurve(const PumpDeliveryCurve& curve){return !active_&&(session_.state()==SessionState::Ready||session_.state()==SessionState::WaitRelease)&&pump_.installDeliveryCurve(curve);}
    SessionState state()const{return session_.state();}
    ShotEstimate estimate()const{return estimate_.estimate();}
    ShotEstimate completedEstimate()const{return completedEstimate_;}
    uint64_t flowStamp()const{return estimate_.flowStamp();}
    control::Grant grant()const{return session_.grant();}
    control::Demand demand(uint64_t now)const{return session_.demandAt(now);}
private:
    ShotEstimate completedEstimate_{};AutoStopPolicy autoStop_{};AutoStopLimits armedLimits_{};AutoStopMode armedMode_=AutoStopMode::None,activeMode_=AutoStopMode::None;uint32_t armedValue_=0;uint64_t shot_=0,started_=0;
    SessionCoordinator session_;const control::Policy policy_;PumpRegulation pump_;ShotEstimator estimate_;control::Periodic schedule_;uint64_t period_;float stopWeight_=0;control::Sample lastPressure_{};bool active_=false,pressureHeld_=false;
};
}
