#pragma once
// Portable review candidate, no GPIO or authorization. Calibrated operating
// domain is supplied by trusted machine configuration, never by a recipe.
#include "../control/ControlPrimitives.h"
namespace gaggia::target {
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
        return cpsWithPerClick(flow,perClick(pressure));
    }
    PumpDemand pressure(float target,float restriction,float p,float measuredFlow,float change) const {
        if(!std::isfinite(target)||target<0||target>c_.maxPressure||!std::isfinite(restriction)||(restriction<0&&restriction!=-1)||
           !std::isfinite(change)||!std::isfinite(measuredFlow)||measuredFlow<0)return {};
        const auto per=perClick(p);
        if(!per.valid)return {};
        return pressureWithPerClick(target,restriction,p,measuredFlow,change,per);
    }
    PumpDemand flow(float target,float restriction,float p,float measuredFlow,float change) const {
        if(!std::isfinite(target)||target<0||!std::isfinite(restriction)||(restriction<0&&restriction!=-1)||restriction>c_.maxPressure||
          !std::isfinite(measuredFlow)||measuredFlow<0||!std::isfinite(change))return {};
        const auto per=perClick(p);
        if(!per.valid)return {};
        // Legacy restriction takes precedence, including a zero flow target.
        if(restriction>0&&p>restriction*0.5f)return pressureWithPerClick(restriction,target,p,measuredFlow,change,per);
        if(target==0)return {0,true};
        const auto v=cpsWithPerClick(target,per);
        return v.valid?quantize(v.value/static_cast<float>(c_.mainsHz)):PumpDemand{};
    }
    // The legacy coefficient is normalized to 60 Hz. Change only the rate,
    // never the calibrated coefficient or pressure envelope. BrewControl
    // calls this at a fresh session boundary with a qualified line snapshot.
    bool bindDetectedRate(unsigned edgeRate){
        const unsigned hz=edgeRate==50||edgeRate==100?50:edgeRate==60||edgeRate==120?60:0;
        if(!hz||!c_.valid())return false;
        c_.mainsHz=hz;return true;
    }
    unsigned mainsHz()const{return c_.mainsHz;}
private:
    // Reuse only the exact validated polynomial value for this decision.
    // No persistent cache, changed float operation order or approximations.
    control::Decoded cpsWithPerClick(float flow,control::Decoded f)const{
        if(!f.valid||!std::isfinite(flow)||flow<0)return {};
        const float capacity=f.value*static_cast<float>(c_.mainsHz);
        if(!std::isfinite(capacity)||capacity<=0)return {};
        if(flow>=capacity)return {static_cast<float>(c_.mainsHz),true};
        return {flow/f.value,true};
    }
    PumpDemand pressureWithPerClick(float target,float restriction,float p,float measuredFlow,float change,control::Decoded per)const{
        if(target==0)return {0,true};
        const auto maintain=cpsWithPerClick(measuredFlow,per),limit=cpsWithPerClick(std::fmax(0.f,restriction),per);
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
    static PumpDemand quantize(float pct){
        if(!std::isfinite(pct)||pct<0||pct>1)return {};
        return {static_cast<unsigned>(pct*100.f),true};
    }
    PumpCalibration c_;
};
// Take timestamp + cumulative count under the same owner lock. No count reset
// required; every session starts with a new baseline. Never use old shot counts.
struct CountSnapshot {uint64_t timeUs=0,total=0;bool valid=false;unsigned edgeRate=0;};
struct FlowInterval {float cps=0,mlPerSecond=0,ml=0;uint64_t clicks=0,elapsedUs=0;bool valid=false;};
class FlowAccounting {
public:
    explicit FlowAccounting(uint64_t maxIntervalUs):max_(maxIntervalUs){}
    bool begin(CountSnapshot s){active_=s.valid&&max_!=0&&physicalHz(s.edgeRate)!=0;prior_=s;return active_;}
    void end(){active_=false;}
    uint64_t lastTime()const{return active_?prior_.timeUs:0;}
    FlowInterval update(CountSnapshot s,float pressure,const PumpRegulation& pump){
        if(!active_||!s.valid||s.edgeRate!=prior_.edgeRate||physicalHz(s.edgeRate)!=pump.mainsHz()||s.timeUs<=prior_.timeUs||s.total<prior_.total){end();return {};}
        const auto elapsed=s.timeUs-prior_.timeUs, clicks=s.total-prior_.total;
        const auto f=pump.perClick(pressure);
        if(elapsed>max_||!f.valid){end();return {};}
        // At most ceil(elapsed * mainsHz) + one boundary activation. Use
        // overflow-safe split arithmetic and allow divider phase shift margin.
        const uint64_t whole=elapsed/1000000, rem=elapsed%1000000;
        const unsigned hz=pump.mainsHz();
        if(whole>(UINT64_MAX-62)/hz){end();return {};}
        const uint64_t bound=whole*hz+(rem*hz+999999)/1000000+1;
        if(clicks>bound){end();return {};}
        const float sec=static_cast<float>(elapsed)/1000000.f;
        const float cps=static_cast<float>(clicks)/sec, ml=static_cast<float>(clicks)*f.value, flow=cps*f.value;
        if(!std::isfinite(cps)||!std::isfinite(ml)||!std::isfinite(flow)){end();return {};}
        prior_=s;return {cps,flow,ml,clicks,elapsed,true};
    }
private:
    static unsigned physicalHz(unsigned rate){switch(rate){case 50:case 60:return rate;case 100:case 120:return rate/2;default:return 0;}}
    uint64_t max_;CountSnapshot prior_{};bool active_=false;
};
// The legacy quartic has one stationary point, a maximum at about -2.55 bar.
// Its derivative has two complex roots and one real root; the minimum over
// any closed interval therefore occurs at an endpoint. Reject a declared
// model range if the actual runtime polynomial is nonpositive at either end.
inline bool usablePumpDomain(const PumpCalibration& c){
    if(!c.valid())return false;
    const PumpRegulation pump(c);
    return pump.perClick(c.minPressure).valid&&pump.perClick(c.maxPressure).valid;
}

}
