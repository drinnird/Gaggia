// Host-only illustrative experiment. No device dependencies or GPIO calls.
// Parameters are synthetic hypotheses, NOT machine tuning or safety limits.
#include "../target/ThermalPlan.h"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <limits>
using namespace gaggia::target;
struct Plant { double gain,lag,loss; };
struct Result { double reach=-1,settle=-1,peak=-1,meanError=0; };
Result run(Plant p,bool predictive){
    // Legacy settings fixture from test_thermal_plan.cpp, not a qualified envelope.
    ThermalPlan legacy({93,140,11,2,3,100,2,4,true,true,900000000});
    constexpr double dt=.02,target=93,ambient=22,end=300;
    double temp=ambient,heat=0,integral=0,prior=temp,duty=0,stable=0;
    Result r; unsigned samples=0;
    for(unsigned i=0;i<unsigned(end/dt);++i){
        const double t=i*dt;
        if(predictive){
            // Idealized sampled fractional heat: no relay/pulse realization.
            const double rate=(temp-prior)/dt;
            const double error=target-temp-4*rate;
            const double raw=.06*error+integral;
            duty=std::clamp(raw,0.,1.);
            // Conditional integration prevents accumulation in saturation.
            if((raw>0&&raw<1)||(raw>=1&&error<0)||(raw<=0&&error>0))
                integral=std::clamp(integral+.008*error*dt,0.,1.);
        }else{
            const auto plan=legacy.step(uint64_t(i)*20000,ThermalMode::Idle,float(temp),0,0);
            if(!plan.valid)throw std::runtime_error("legacy plan invalid");
            duty=plan.heat?1:0;
        }
        prior=temp;
        heat+=(duty-heat)*dt/p.lag;
        temp+=(p.gain*heat-p.loss*(temp-ambient))*dt;
        if(!std::isfinite(temp)||duty<0||duty>1)throw std::runtime_error("simulation invalid");
        r.peak=std::max(r.peak,temp);
        if(r.reach<0&&temp>=target-1)r.reach=t;
        if(std::abs(temp-target)<=1){stable+=dt;if(stable>=10&&r.settle<0)r.settle=t-10;}else stable=0;
        if(t>=end-60){r.meanError+=std::abs(temp-target);++samples;}
    }
    r.meanError/=samples;return r;
}
int main(){
    std::cout<<"Synthetic cold-start comparison; 300 s; ideal fractional demand; no hardware authorization.\n";
    std::cout<<"gain,lag,loss,algorithm,first_within_1C_s,first_10s_band_start_s,peak_C,last_60s_MAE_C\n"<<std::fixed<<std::setprecision(2);
    for(Plant p: {Plant{1.2,2,.002},Plant{1.2,6,.002},Plant{1.2,12,.002},Plant{.8,6,.004},Plant{1.6,6,.001}}){
        for(bool candidate:{false,true}){auto r=run(p,candidate);std::cout<<p.gain<<','<<p.lag<<','<<std::setprecision(4)<<p.loss<<std::setprecision(2)<<','<<(candidate?"predictive PI":"legacy ThermalPlan")<<','<<r.reach<<','<<r.settle<<','<<r.peak<<','<<r.meanError<<'\n';}
    }
    std::cout<<"-1 means not reached. No acceptance threshold; no brew/steam or protection model.\n";
}
