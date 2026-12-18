#pragma once
// Portable review candidate, no GPIO or authorization. Calibrated operating
// domain is supplied by trusted machine configuration, never by a recipe.
#include "../control/ControlPrimitives.h"
namespace gaggia::wp50_reference {
struct PumpCalibration {
    unsigned mainsHz;
    float zeroFlowPerClick, minPressure, maxPressure;
    bool valid() const {
        return (mainsHz==50||mainsHz==60)&&std::isfinite(zeroFlowPerClick)&&zeroFlowPerClick>0.045f&&
          std::isfinite(minPressure)&&std::isfinite(maxPressure)&&minPressure<=0&&maxPressure>0;
    }
};
struct PumpDemand { unsigned percent=0; bool valid=false; };
class PumpRegulation {
public:
    explicit PumpRegulation(PumpCalibration c):c_(c){}
    control::Decoded perClick(float p) const {
        if(!c_.valid()||!std::isfinite(p)||p<c_.minPressure||p>c_.maxPressure)return {};
        // Legacy B03 candidate: analytic limit at zero, same polynomial.
        const float f=(-0.009f*p+0.0018f*p*p)+(c_.zeroFlowPerClick-0.045f)
           -(0.015f+(0.0033f-(0.000685f-0.000045f*p)*p)*p)*p;
        const float scaled=f*(60.f/static_cast<float>(c_.mainsHz));
        if(!std::isfinite(scaled)||scaled<=0)return {};
        return {scaled,true};
    }
    control::Decoded cpsFor(float flow,float pressure) const {
        auto f=perClick(pressure);
        if(!f.valid||!std::isfinite(flow)||flow<0)return {};
        // Saturate before division to avoid overflow at very low positive f.
        const float capacity=f.value*static_cast<float>(c_.mainsHz);
        if(!std::isfinite(capacity)||capacity<=0)return {};
        if(flow>=capacity)return {static_cast<float>(c_.mainsHz),true};
        return {flow/f.value,true};
    }
    PumpDemand pressure(float target,float restriction,float p,float measuredFlow,float change) const {
        if(!std::isfinite(target)||target<0||target>c_.maxPressure||!std::isfinite(restriction)||(restriction<0&&restriction!=-1)||
           !std::isfinite(change)||!std::isfinite(measuredFlow)||measuredFlow<0||!perClick(p).valid)return {};
        if(target==0)return {0,true};
        const auto maintain=cpsFor(measuredFlow,p),limit=cpsFor(std::fmax(0.f,restriction),p);
        if(!maintain.valid||!limit.valid)return {};
        const float cap=restriction<=0?1.f:limit.value/static_cast<float>(c_.mainsHz);
        const float hold=maintain.value/static_cast<float>(c_.mainsHz);
        const float diff=target-p;
        float pct=0;
        if(diff>2.f)pct=std::fmin(cap,0.25f+0.2f*diff);
        else if(diff>0.f)pct=std::fmin(cap,hold*0.95f+0.1f+0.2f*diff);
        else if(change<0)pct=std::fmin(cap,hold*0.2f);
        return quantize(pct);
    }
    PumpDemand flow(float target,float restriction,float p,float measuredFlow,float change) const {
        if(!std::isfinite(target)||target<0||!std::isfinite(restriction)||(restriction<0&&restriction!=-1)||restriction>c_.maxPressure||
          !std::isfinite(measuredFlow)||measuredFlow<0||!std::isfinite(change)||!perClick(p).valid)return {};
        // Legacy restriction takes precedence, including a zero flow target.
        if(restriction>0&&p>restriction*0.5f)return pressure(restriction,target,p,measuredFlow,change);
        if(target==0)return {0,true};
        const auto v=cpsFor(target,p);
        return v.valid?quantize(v.value/static_cast<float>(c_.mainsHz)):PumpDemand{};
    }
    unsigned mainsHz()const{return c_.mainsHz;}
private:
    static PumpDemand quantize(float pct){
        if(!std::isfinite(pct)||pct<0||pct>1)return {};
        return {static_cast<unsigned>(pct*100.f),true};
    }
    PumpCalibration c_;
};
}
