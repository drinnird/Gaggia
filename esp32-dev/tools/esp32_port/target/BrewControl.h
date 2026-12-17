#pragma once
#include "ShotEstimator.h"
#include "SessionCoordinator.h"
namespace gaggia::target {
// Fixed trusted command, supplied by a future qualified legacy phase engine.
// Not a profile importer or a production calibration. No physical sink.
struct BrewCommand {
    PredictivePhase phase{};float target=0,restriction=0,stopWeight=0;
    bool valid()const{return phase.valid()&&std::isfinite(target)&&target>=0&&std::isfinite(restriction)&&restriction>=0&&std::isfinite(stopWeight)&&stopWeight>=0;}
};
// One-owner integration of sensor/line snapshots, per-shot estimator, pump
// regulation and the existing session authorization. Non-brew modes denied
// by this component; their controllers will be separate.
class BrewControl {
public:
    BrewControl(control::Policy policy,PumpCalibration calibration,uint64_t flowPeriod,uint64_t maxFlowInterval):
        session_(policy),policy_(policy),pump_(calibration),estimate_(maxFlowInterval,policy.maxPressureAge),period_(flowPeriod){}
    template<class Pump> void tick(uint64_t now,SessionInput input,const BrewCommand& requested,Pump& backend){
        backend.poll(now);
        auto st=backend.stats();const CountSnapshot count{now,st.activations,st.rate!=0&&st.fault==ShadowFault::None,st.rate};
        // Start only after a ready, locally selected brew. Snapshot global stop
        // weight at session start; phase target/restriction may change later.
        if(session_.state()==SessionState::Ready&&input.selection==Selection::Brew&&!input.rawReleased&&!input.stop&&!input.completed){
            if(!requested.valid()||!period_||!estimate_.begin(count,input.pressure,pump_)||!schedule_.start(now,period_))input.inputFault=true;
            else {active_=true;stopWeight_=requested.stopWeight;}
        }
        control::Demand demand{};
        if(input.selection!=Selection::None&&input.selection!=Selection::Brew)input.inputFault=true;
        if(active_&&input.selection==Selection::Brew&&!input.rawReleased&&!input.stop&&!input.completed&&!input.inputFault){
            if(!requested.valid()||requested.stopWeight!=stopWeight_||!control::usable(input.pressure,now,policy_.maxPressureAge,policy_.minPressure,policy_.maxPressure)||!estimate_.pressure(input.pressure,pump_))input.inputFault=true;
            else {
                auto release=schedule_.poll(now);
                if(release.error||release.missed||(release.due&&!estimate_.flow(count,pump_,requested.phase)))input.inputFault=true;
                else {
                    auto e=estimate_.estimate();
                    if(stopWeight_>0&&e.weight>=stopWeight_)input.completed=true;
                    else {
                        auto d=requested.phase.pressureMode?pump_.pressure(requested.target,requested.restriction,e.pressure,e.flow,e.pressureSpeed):pump_.flow(requested.target,requested.restriction,e.pressure,e.flow,e.pressureSpeed);
                        if(!d.valid)input.inputFault=true;else {demand.pump=static_cast<float>(d.percent);demand.valve=true;}
                    }
                }
            }
        }
        session_.tick(now,input,demand,backend,now); // no heater authorization here
        if(active_&&session_.state()!=SessionState::Running){active_=false;estimate_.end();}
    }
    template<class Pump> void abort(uint64_t now,Pump& backend){SessionInput fault{};fault.inputFault=true;session_.tick(now,fault,{},backend,now);active_=false;estimate_.end();}
    SessionState state()const{return session_.state();}
    ShotEstimate estimate()const{return estimate_.estimate();}
    control::Demand demand(uint64_t now)const{return session_.demandAt(now);}
private:
    SessionCoordinator session_;const control::Policy policy_;PumpRegulation pump_;ShotEstimator estimate_;control::Periodic schedule_;uint64_t period_;float stopWeight_=0;bool active_=false;
};
}
