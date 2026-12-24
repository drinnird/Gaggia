#include "PumpRegulation.h"
#include "ShadowPump.h"
#include <cassert>
#include <iostream>
using namespace gaggia::target;
using namespace gaggia::simulation;
int main(){
    unsigned windows=0;
    for(unsigned rate:{50u,60u,100u,120u}){
        LineTiming t{};assert(timingFor(rate,t));const unsigned hz=rate/t.divider;
        ShadowPump shadow;assert(shadow.reset(0));uint64_t now=0;
        auto arm=[](uint64_t){return true;};
        for(int i=0;i<33;i++){now+=t.nominalUs;shadow.edge(now,arm);}
        assert(shadow.stats().rate==rate);
        PumpRegulation pump({hz,.27f,-.2f,12.f});FlowAccounting flow(200000);
        assert(flow.begin({now,shadow.stats().activations,true,rate}));
        uint64_t accounted=0, previous=0;
        for(unsigned i=1;i<=1200;i++){
            unsigned demand=(i*19)%101;
            const auto commandAt=now+t.nominalUs-100;
            assert(shadow.command(commandAt,demand,demand?30000:0));
            now+=t.nominalUs;shadow.edge(now,arm);
            if(shadow.stats().pending)shadow.expired(now+t.gateUs);
            assert(shadow.stats().fault==ShadowFault::None);
            if(i%5==0){
                auto f=flow.update({now+t.gateUs,shadow.stats().activations,true,rate},4,pump);
                assert(f.valid&&f.clicks==shadow.stats().activations-previous);
                assert(std::fabs(f.ml-f.mlPerSecond*(float(f.elapsedUs)/1000000.f))<1e-5f);
                accounted+=f.clicks;previous=shadow.stats().activations;++windows;
            }
        }
        assert(accounted==shadow.stats().activations);
        assert(shadow.command(now+t.gateUs,0,0));flow.end();
        assert(flow.begin({now+t.gateUs,accounted,true,rate}));now+=t.nominalUs;shadow.edge(now,arm);
        auto f=flow.update({now,shadow.stats().activations,true,rate},4,pump);assert(f.valid&&f.clicks==0&&f.cps==0);
        shadow.poll(now+2*t.nominalUs);assert(shadow.stats().fault!=ShadowFault::None);
        assert(!flow.update({now+2*t.nominalUs,shadow.stats().activations,false,rate},4,pump).valid);
    }
    std::cout<<"PASS: "<<windows<<" integrated flow accounting windows across four line rates; total counts conserved, session isolation, fault invalidation\n";
}
