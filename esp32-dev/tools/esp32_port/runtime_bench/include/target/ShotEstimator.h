#pragma once
#include "PumpRegulation.h"
namespace gaggia::target {
// Per-shot version of the legacy scalar filter recurrence. No dynamic memory.
// Seed pressure from the first fresh sample rather than a previous shot.
class ShotFilter {
public:
    ShotFilter(float measurementError,float process):initial_(measurementError),q_(process),error_(measurementError){}
    void reset(float value=0){value_=value;error_=initial_;}
    control::Decoded update(float measurement){
        if(!std::isfinite(measurement))return {};
        const float gain=error_/(error_+initial_);
        const float next=value_+gain*(measurement-value_);
        const float error=(1-gain)*error_+std::fabs(value_-next)*q_;
        if(!std::isfinite(next)||!std::isfinite(error)||error<0)return {};
        value_=next;error_=error;return {value_,true};
    }
    float value()const{return value_;}
private:float initial_,q_,error_,value_=0;
};
// This metadata must be translated from a verified LEGACY phase, not imported
// profile fields. Phase index/soak mapping is a separate integration obligation.
struct PredictivePhase {
    bool pressureMode=false,preinfusionFinished=false,soakEnabled=false,reduceRisingFlow=false;
    float preinfusionTarget=0,multiFlowStart=0,transitionFlowStart=0;
    bool valid()const{return std::isfinite(preinfusionTarget)&&preinfusionTarget>=0&&std::isfinite(multiFlowStart)&&multiFlowStart>=0&&std::isfinite(transitionFlowStart)&&transitionFlowStart>=0;}
};
struct PredictiveInput {float pressure=0,pressureSpeed=0,flow=0,flowSpeed=0,water=0,cps=0;};
class OutputDetector {
public:
    void reset(){*this=OutputDetector{};}
    void forceStart(){forced_=true;}
    bool output()const{return output_;}
    bool update(const PredictiveInput& v,const PredictivePhase& p){
        if(!p.valid()||!std::isfinite(v.pressure)||!std::isfinite(v.pressureSpeed)||!std::isfinite(v.flow)||v.flow<0||!std::isfinite(v.flowSpeed)||!std::isfinite(v.water)||v.water<0||!std::isfinite(v.cps)||v.cps<0)return false;
        if(forced_||output_||v.water>=65.f){output_=true;return true;}
        // Legacy divides by zero here. Do not infer puck resistance from no flow.
        if(v.flow<=0)return true;
        const float resistance=v.pressure*1000.f/v.flow;
        if(!std::isfinite(resistance))return false;
        const float delta=resistance-resistance_;
        if(!std::isfinite(delta))return false;
        resistance_=resistance;
        // Preserve legacy's effective pressureDrop expression (pump clicks/s,
        // truncated to long in SensorState). Not a physical resistance model.
        const float drop=std::fmax(1.f,std::floor(v.cps));
        const float trueResistance=-(.0002964f*v.flow)/(.0026f*drop);
        if(!std::isfinite(trueResistance))return false;
        if(!p.preinfusionFinished&&p.soakEnabled){
            if(targetReached_){if(p.preinfusionTarget-v.pressure>1.f)output_=true;else return true;}
            if(!targetReached_&&v.pressure<p.preinfusionTarget)return true;
            targetReached_=true;return true;
        }
        if(v.pressure<2.1f)return true;
        if(p.pressureMode&&(std::fabs(v.pressureSpeed)>5.f||std::fabs(v.flowSpeed)>2.f||delta>500.f||resistance<1100.f))return true;
        if(trueResistance<-.015f)return true;
        output_=true;return true;
    }
private:bool forced_=false,output_=false,targetReached_=false;float resistance_=0;
};
struct ShotEstimate {
    float pressure=0,pressureSpeed=0,flow=0,flowSpeed=0,water=0,weight=0,consideredVolume=0;
    uint64_t clicks=0;bool output=false,valid=false;
};
class ShotEstimator {
public:
    ShotEstimator(uint64_t maxFlowInterval,uint64_t maxPressureInterval):account_(maxFlowInterval),maxPressure_(maxPressureInterval){}
    bool begin(CountSnapshot count,control::Sample pressure,const PumpRegulation& pump){
        end();state_={};haveFlow_=false;detector_.reset();pressureFilter_.reset(pressure.value);flowFilter_.reset();volumeFilter_.reset();
        if(!maxPressure_||!pressure.valid||pressure.time>count.timeUs||count.timeUs-pressure.time>maxPressure_||!pump.perClick(pressure.value).valid||(count.edgeRate!=pump.mainsHz()&&count.edgeRate!=2*pump.mainsHz())||!account_.begin(count))return false;
        lastPressure_=pressure.time;lastRaw_=pressure.value;state_.pressure=pressure.value;state_.valid=active_=true;return true;
    }
    bool pressure(control::Sample s,const PumpRegulation& pump){
        if(!active_||!s.valid||s.time<lastPressure_||s.time-lastPressure_>maxPressure_||!pump.perClick(s.value).valid)return fail();
        if(s.time==lastPressure_)return s.value==lastRaw_?true:fail(); // same mailbox sample, no duplicate filter update
        const float prior=state_.pressure;auto filtered=pressureFilter_.update(s.value);
        if(!filtered.valid)return fail();
        const float speed=(filtered.value-prior)/(static_cast<float>(s.time-lastPressure_)/1e6f);
        if(!std::isfinite(speed))return fail();
        state_.pressure=filtered.value;state_.pressureSpeed=speed;lastPressure_=s.time;lastRaw_=s.value;return true;
    }
    bool flow(CountSnapshot s,const PumpRegulation& pump,const PredictivePhase& phase){
        if(!active_||!phase.valid()||s.timeUs<lastPressure_||s.timeUs-lastPressure_>maxPressure_)return fail();
        const auto f=account_.update(s,state_.pressure,pump);
        if(!f.valid||state_.clicks>UINT64_MAX-f.clicks)return fail();
        const float seconds=static_cast<float>(f.elapsedUs)/1e6f;
        const float previous=state_.flow;auto filtered=flowFilter_.update(f.mlPerSecond);
        if(!filtered.valid)return fail();
        state_.flow=filtered.value;state_.flowSpeed=(state_.flow-previous)/seconds;
        const float considered=state_.flow*seconds;
        if(!detector_.update({state_.pressure,state_.pressureSpeed,state_.flow,state_.flowSpeed,state_.water,f.cps},phase))return fail();
        if(detector_.output()){
            float volume=std::fmax(considered,f.ml);
            if(phase.reduceRisingFlow&&state_.pressureSpeed>.15f&&(state_.pressure<phase.multiFlowStart*.9f||state_.pressure<phase.transitionFlowStart*.9f))volume*=.3f;
            auto smoothed=volumeFilter_.update(volume);if(!smoothed.valid)return fail();
            state_.consideredVolume=smoothed.value;state_.weight+=volume;
        }
        state_.water+=considered;state_.clicks+=f.clicks;state_.output=detector_.output();
        if(!std::isfinite(state_.weight)||!std::isfinite(state_.water)||!std::isfinite(state_.flowSpeed))return fail();
        haveFlow_=true;return true;
    }
    void forceStart(){if(active_)detector_.forceStart();}
    void end(){active_=false;account_.end();state_.valid=false;}
    ShotEstimate estimate()const{return state_;}
    // Beginning an estimator is not a measured flow interval.
    uint64_t flowStamp()const{return active_&&haveFlow_?account_.lastTime():0;}
private:
    bool fail(){end();return false;}
    FlowAccounting account_;uint64_t maxPressure_,lastPressure_=0;bool active_=false,haveFlow_=false;float lastRaw_=0;
    ShotFilter pressureFilter_{.6f,.1f},flowFilter_{.1f,.01f},volumeFilter_{.1f,.1f};
    OutputDetector detector_;ShotEstimate state_{};
};
}
