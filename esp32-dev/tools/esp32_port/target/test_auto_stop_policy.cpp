#include "AutoStopPolicy.h"
#include <cassert>
#include <iostream>
#include <limits>
using namespace gaggia::target;
int main(){
    constexpr AutoStopLimits l{120,200,100000};
    for(unsigned s=1;s<=120;++s){AutoStopPolicy p;assert(p.begin(1,100,AutoStopMode::Time,s,l));assert(!p.begin(2,100,AutoStopMode::Time,s,l));assert(p.observe({1,100+uint64_t(s)*1000000-1})==AutoStopResult::Continue);assert(p.observe({1,100+uint64_t(s)*1000000})==AutoStopResult::Reached);assert(p.observe({1,100+uint64_t(s)*1000000+1})==AutoStopResult::Reached);assert(!p.end(2));assert(p.end(1));assert(!p.begin(1,100,AutoStopMode::None,0,l));}
    for(unsigned v=1;v<=200;++v){AutoStopPolicy p;assert(p.begin(1,100,AutoStopMode::Volume,v,l));assert(p.observe({1,101,101,float(v)-.1f,true})==AutoStopResult::Continue);assert(p.observe({1,102,102,float(v),false})==AutoStopResult::Unavailable);assert(p.observe({1,103,103,float(v),true})==AutoStopResult::Reached);assert(p.end(1));}
    AutoStopPolicy p;assert(!p.begin(1,0,AutoStopMode::Weight,40,l));assert(!p.begin(1,0,AutoStopMode::Time,121,l));assert(!p.begin(1,0,AutoStopMode::Volume,201,l));assert(p.begin(1,100,AutoStopMode::Volume,10,l));assert(p.observe({2,101,101,20,true})==AutoStopResult::Invalid);assert(p.observe({1,101,99,20,true})==AutoStopResult::Unavailable);assert(p.observe({1,102,103,20,true})==AutoStopResult::Unavailable);assert(p.observe({1,103,103,std::numeric_limits<float>::quiet_NaN(),true})==AutoStopResult::Unavailable);assert(p.observe({1,200000,100,20,true})==AutoStopResult::Unavailable);assert(p.observe({1,200001,200001,5,true})==AutoStopResult::Continue);assert(p.observe({1,200002,200001,6,true})==AutoStopResult::Invalid);assert(p.observe({1,200003,200003,20,true})==AutoStopResult::Invalid);assert(p.end(1));assert(p.begin(2,0,AutoStopMode::Time,1,l));assert(p.observe({2,100})==AutoStopResult::Continue);assert(p.observe({2,99})==AutoStopResult::Invalid);assert(p.end(2));assert(p.begin(3,0,AutoStopMode::None,0,l));assert(p.observe({3,UINT64_MAX})==AutoStopResult::Continue);
    std::cout<<"Auto-stop candidate: 120 time and 200 volume thresholds; stale/missing evidence, replay, regression, unsupported weight and manual default passed. No control authority.\n";
}
