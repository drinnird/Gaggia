#include "Wp50PumpReference.h"
#include "PumpRegulation.h"
#include <cassert>
#include <cstring>
#include <iostream>
#include <limits>
#include <random>
#include <string>
using namespace gaggia::target;
namespace ref=gaggia::wp50_reference;
using gaggia::control::Decoded;
static void equal(Decoded a,Decoded b){assert(a.valid==b.valid&&std::memcmp(&a.value,&b.value,sizeof(float))==0);}
static void equal(PumpDemand a,ref::PumpDemand b){assert(a.valid==b.valid&&a.percent==b.percent);}
static float raw(uint32_t x){float f;std::memcpy(&f,&x,sizeof f);return f;}
static void decisions(){
    std::mt19937 rng(0x51);size_t n=0;
    const float values[]={-std::numeric_limits<float>::infinity(),-1.f,-0.f,0.f,0.000001f,.1f,.5f,1.f,2.f,4.f,6.f,9.f,12.f,13.f,std::numeric_limits<float>::max(),std::numeric_limits<float>::infinity(),std::numeric_limits<float>::quiet_NaN()};
    for(unsigned hz:{0u,50u,60u,100u})for(float zero:{.045f,.046f,.27f,.4f,std::numeric_limits<float>::quiet_NaN()}){
        PumpRegulation p({hz,zero,-.2f,12});ref::PumpRegulation q({hz,zero,-.2f,12});
        for(unsigned i=0;i<25000;++i){
            auto pick=[&](){return i%4==0?values[rng()%(sizeof values/sizeof *values)]:i%4==1?raw(rng()):float(int(rng()%1601)-200)/100.f;};
            const auto target=pick(),restriction=pick(),pressure=pick(),flow=pick(),change=pick();
            equal(p.perClick(pressure),q.perClick(pressure));equal(p.cpsFor(target,pressure),q.cpsFor(target,pressure));
            equal(p.pressure(target,restriction,pressure,flow,change),q.pressure(target,restriction,pressure,flow,change));
            equal(p.flow(target,restriction,pressure,flow,change),q.flow(target,restriction,pressure,flow,change));n+=4;
        }
    }
    std::cout<<n<<" exact WP50/WP51 pump and polynomial comparisons; finite, saturation, raw float, NaN, infinity, invalid calibration and rate cases passed.\n";
}
int main(){decisions();}
