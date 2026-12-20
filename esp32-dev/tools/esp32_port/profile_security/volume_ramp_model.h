#pragma once
// Host-only design experiment: volume-clock target progression. Deliberately
// not included by any controller, API, SDK probe or firmware translation unit.
// Volume inputs are cumulative estimated delivered water, not measured yield.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
namespace gaggia::profile_research {
enum class Shape:uint8_t {Linear,EaseIn,EaseOut,EaseInOut,Instant};
struct RampSpec {double start=0,end=0,spanMl=0;Shape shape=Shape::Linear;};
struct RampSample {double target=0,progress=0;bool complete=false;};
class VolumeRampModel {
public:
    bool begin(RampSpec spec,double baselineMl){
        // Never leave an old ramp armed after rejected initialization.
        *this=VolumeRampModel{};
        if(!finiteNonnegative(spec.start)||!finiteNonnegative(spec.end)||!std::isfinite(spec.spanMl)||spec.spanMl<=0||!finiteNonnegative(baselineMl)||static_cast<unsigned>(spec.shape)>static_cast<unsigned>(Shape::Instant))return false;
        spec_=spec;baseline_=last_=baselineMl;valid_=true;return true;
    }
    bool sample(double cumulativeMl,RampSample& out){
        out={};if(!valid_||!finiteNonnegative(cumulativeMl)||cumulativeMl<last_){valid_=false;return false;}
        last_=cumulativeMl;
        const double progress=std::min(1.,(cumulativeMl-baseline_)/spec_.spanMl);
        double f=progress;switch(spec_.shape){case Shape::Linear:break;case Shape::EaseIn:f=std::pow(f,1.675);break;case Shape::EaseOut:f=1.-std::pow(1.-f,1.675);break;case Shape::EaseInOut:f=.5*(std::sin((f-.5)*3.14159265358979323846)+1.);break;case Shape::Instant:f=1.;break;}
        const double target=spec_.start+(spec_.end-spec_.start)*f;
        if(!std::isfinite(target)){valid_=false;return false;}
        out={target,progress,progress>=1.||spec_.shape==Shape::Instant};return true;
    }
private:
    static bool finiteNonnegative(double v){return std::isfinite(v)&&v>=0.;}
    RampSpec spec_{};double baseline_=0,last_=0;bool valid_=false;
};
}
