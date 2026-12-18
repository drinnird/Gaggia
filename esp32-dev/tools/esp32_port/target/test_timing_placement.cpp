#include "ShadowPump.h"
#include <cassert>
#include <iostream>
#include <random>
using namespace gaggia::simulation;
// Frozen pre-WP17 qualifier logic, independent of new constant expressions.
struct Reference {
    bool have=false;unsigned n=0,mask=15;uint64_t last=0;
    unsigned edge(uint64_t now){
        if(!have){have=true;last=now;return 0;}
        if(now<=last){*this={};return 0;}
        auto delta=now-last;last=now;
        constexpr unsigned rates[]{50,60,100,120};
        constexpr uint64_t periods[]{20000,16667,10000,8333};
        for(unsigned i=0;i<4;++i)if(delta<periods[i]*95/100||delta>periods[i]*105/100)mask&=~(1u<<i);
        if(!mask){*this={};have=true;last=now;return 0;}
        if(n<32)++n;
        if(n!=32)return 0;
        for(unsigned i=0;i<4;++i)if(mask==(1u<<i))return rates[i];
        return 0;
    }
};
int main(){
    uint64_t checks=0;
    for(unsigned d=7000;d<=22000;++d){
        Reference ref;FrequencyQualifier q;uint64_t now=1;
        for(unsigned i=0;i<40;++i){assert(ref.edge(now)==q.edge(now));now+=d;++checks;}
    }
    std::mt19937 rng(1717);
    for(unsigned rate:{50u,60u,100u,120u}){
        LineTiming t{};assert(timingFor(rate,t));Reference ref;FrequencyQualifier q;uint64_t now=1000000;
        for(unsigned i=0;i<20000;++i){
            if(i%271==0)now-=200;else if(i%197==0)now+=UINT64_C(5000000000);else now+=t.nominalUs+int(rng()%901)-450;
            assert(ref.edge(now)==q.edge(now));++checks;
        }
    }
    std::cout<<"PASS: "<<checks<<" qualification decisions match frozen pre-WP17 logic, including all interval boundaries, mixed jitter, clock regression and large gaps\n";
}
