#include "volume_ramp_model.h"
#include <cassert>
#include <iostream>
#include <random>
using namespace gaggia::profile_research;
int main(){
    VolumeRampModel model;RampSample out{};unsigned comparisons=0;
    std::mt19937 rng(94);std::uniform_real_distribution<double> amount(0.1,100.),value(0.,12.);
    // Increasing/decreasing ramps, four continuous shapes and instant.
    for(unsigned n=0;n<1000;++n){const double start=value(rng),end=value(rng),span=amount(rng),base=amount(rng);const auto shape=static_cast<Shape>(n%5);
        assert(model.begin({start,end,span,shape},base));double previous=start;
        for(unsigned i=0;i<=100;++i){const double x=base+span*i/100.;assert(model.sample(x,out));assert(out.progress>=0&&out.progress<=1);assert(out.target>=std::min(start,end)-1e-12&&out.target<=std::max(start,end)+1e-12);assert((end-start)*(out.target-previous)>=-1e-12);previous=out.target;++comparisons;}
        // Once above the ramp span, the target stays at the endpoint.
        assert(model.sample(base+span*2.,out)&&out.complete&&std::abs(out.target-end)<1e-12);
        assert(model.sample(base+span*2.,out)&&out.complete); // zero flow / no progress
        assert(!model.sample(base,out)&&!model.sample(base+span*3.,out)); // regression latches invalid
    }
    assert(model.begin({1,9,10,Shape::Linear},50));assert(model.sample(55,out)&&out.target==5&&out.progress==.5&&!out.complete);assert(model.sample(55,out)&&out.target==5);assert(model.sample(60,out)&&out.target==9&&out.complete);
    assert(model.begin({9,3,10,Shape::Linear},60));assert(model.sample(60,out)&&out.target==9);assert(model.sample(65,out)&&out.target==6); // new stage baseline
    const double nan=std::numeric_limits<double>::quiet_NaN(),inf=std::numeric_limits<double>::infinity();
    for(double bad:{0.,-1.,nan,inf}){assert(!model.begin({1,2,bad,Shape::Linear},0));assert(!model.sample(0,out));}
    assert(!model.begin({nan,2,10,Shape::Linear},0));assert(!model.begin({1,inf,10,Shape::Linear},0));assert(!model.begin({1,2,10,Shape::Linear},-1));assert(!model.begin({1,2,10,static_cast<Shape>(255)},0));
    assert(model.begin({1,2,10,Shape::Linear},0));assert(!model.sample(nan,out)&&!model.sample(1,out));
    std::cout<<comparisons<<" host-only volume ramp samples; monotonic bounds, endpoints, no-flow hold, stage reset, rollback latch and invalid input rejection passed. No Gen3 equivalence, controller or hardware authorization.\n";
}
