#include "../target/ShotEstimator.h"
#include "functional/predictive_weight.h"
#include <cassert>
#include <random>
#include <iostream>
using namespace gaggia::target;
int preInfusionFinishedPhaseIdx=3;
int main(){
    std::mt19937 rng(221);unsigned comparisons=0;
    for(unsigned fixture=0;fixture<1000;++fixture){
        PredictiveWeight original;original.reset();OutputDetector detector;
        eepromValues_t cfg{};auto& p=ACTIVE_PROFILE(cfg);p.preinfusionState=true;p.soakState=fixture%2;p.soakTimePressure=3;p.soakTimeFlow=4;p.preinfusionBar=3;p.preinfusionFlowPressureTarget=3;
        Phase legacy{};legacy.type=fixture%3?PHASE_TYPE::PHASE_TYPE_PRESSURE:PHASE_TYPE::PHASE_TYPE_FLOW;
        ShotSnapshot snap{};CurrentPhase phase(0,legacy,0,snap);
        for(unsigned i=0;i<60;++i){
            SensorState s{};s.smoothedPressure=static_cast<float>(rng()%900+1)/100;s.smoothedPumpFlow=static_cast<float>(rng()%400+1)/100;
            s.pressureChangeSpeed=static_cast<float>(int(rng()%120)-60)/10;s.pumpFlowChangeSpeed=static_cast<float>(int(rng()%60)-30)/10;s.pumpClicks=rng()%60;s.waterPumped=static_cast<float>(i);
            int index=i/15;phase.update(index,legacy,i*50);
            const bool pressure=legacy.type==PHASE_TYPE::PHASE_TYPE_PRESSURE;
            PredictivePhase m{pressure,index>= (p.soakState?2:3),p.soakState,false,3,0,0};
            original.update(s,phase,cfg);assert(detector.update({s.smoothedPressure,s.pressureChangeSpeed,s.smoothedPumpFlow,s.pumpFlowChangeSpeed,s.waterPumped,static_cast<float>(s.pumpClicks)},m));
            assert(original.isOutputFlow()==detector.output());++comparisons;
        }
    }
    OutputDetector d;PredictivePhase phase{};
    assert(d.update({8,0,0,0,0,0},phase)&&!d.output());
    assert(!d.update({8,0,NAN,0,0,0},phase));
    assert(d.update({0,0,0,0,65,0},phase)&&d.output());d.reset();assert(!d.output());d.forceStart();assert(d.update({},phase)&&d.output());
    std::cout<<"PASS: "<<comparisons<<" output-start decisions compared to original predictive_weight.h (nonzero flow); zero-flow, nonfinite, forced and reset checks\n";
}
