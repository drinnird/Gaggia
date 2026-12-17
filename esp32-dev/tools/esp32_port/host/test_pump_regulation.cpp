#include "../target/PumpRegulation.h"
#include "pump.h"
#include "PSM.h"
#include <cassert>
#include <iostream>
#include <random>
using namespace gaggia::target;
int main(){
    unsigned comparisons=0, rejected=0, boundaries=0;
    std::mt19937 rng(912);
    for(unsigned hz:{50u,60u}){
        pumpInit(hz,0.27f);PumpRegulation p({hz,.27f,-.2f,12.f});
        for(int i=0;i<=1200;++i){float pressure=i/100.f;auto f=p.perClick(pressure);float legacy=getPumpFlowPerClick(pressure);
            if(legacy<=0){assert(!f.valid);++rejected;continue;}
            assert(f.valid&&std::fabs(f.value-legacy)<1e-6f);++comparisons;
        }
        for(unsigned i=0;i<12000;++i){
            SensorState s{};s.smoothedPressure=(rng()%901)/100.f;s.smoothedPumpFlow=(rng()%701)/100.f;s.pressureChangeSpeed=(int(rng()%401)-200)/100.f;
            float target=(rng()%901)/100.f, restriction=(rng()%701)/100.f;
            auto d=p.pressure(target,restriction,s.smoothedPressure,s.smoothedPumpFlow,s.pressureChangeSpeed);
            assert(d.valid);setPumpPressure(target,restriction,s);
            assert(d.percent==psmHostLastDemand);++comparisons;
            target=(1+rng()%700)/100.f;restriction=(rng()%901)/100.f;
            d=p.flow(target,restriction,s.smoothedPressure,s.smoothedPumpFlow,s.pressureChangeSpeed);
            assert(d.valid);setPumpFlow(target,restriction,s);
            assert(d.percent==psmHostLastDemand);++comparisons;
        }
        FlowAccounting a(200000);assert(a.begin({1000000,90,true,hz}));
        auto f=a.update({1050000,92,true,hz},3,p);assert(f.valid&&f.clicks==2&&std::fabs(f.cps-40)<.001f);
        f=a.update({1110000,95,true,hz},3,p);assert(f.valid&&f.clicks==3&&std::fabs(f.cps-50)<.001f);
        assert(!a.update({1110000,95,true,hz},3,p).valid);assert(!a.update({1160000,97,true,hz},3,p).valid);
        assert(a.begin({2000000,100,true,hz}));f=a.update({2050000,100,true,hz},3,p);assert(f.valid&&f.clicks==0&&f.ml==0); // separate shot
        assert(!a.update({2100000,99,true,hz},3,p).valid);
        assert(a.begin({3000000,100,true,hz}));assert(!a.update({3050000,200,true,hz},3,p).valid);
        assert(a.begin({4000000,100,true,hz}));assert(!a.update({4300000,103,true,hz},3,p).valid);
        assert(a.begin({5000000,100,true,hz}));assert(!a.update({5050000,103,false,hz},3,p).valid);
        assert(a.begin({6000000,100,true,hz}));assert(!a.update({6050000,102,true,hz==50?60u:50u},3,p).valid);
        assert(a.begin({7000000,100,true,hz==50?60u:50u}));assert(!a.update({7050000,102,true,hz==50?60u:50u},3,p).valid);
        for(float invalid:{NAN,INFINITY,-INFINITY,-1.f}){
            assert(!p.pressure(invalid,0,3,1,0).valid);assert(!p.flow(invalid,0,3,1,0).valid);
            assert(!p.flow(1,0,3,invalid,0).valid);assert(!p.cpsFor(invalid,3).valid);
        }
        assert(!p.pressure(8,0,3,1,NAN).valid);assert(!p.flow(1,0,3,1,INFINITY).valid);
        assert(!p.flow(1,0,13,1,0).valid);
        for(int i=0;i<=900;++i){SensorState s{};s.smoothedPressure=i/100.f;s.smoothedPumpFlow=1;s.pressureChangeSpeed=-.2f;
            for(float restriction:{-1.f,0.f,8.f}){
                auto a=p.flow(0,restriction,s.smoothedPressure,1,-.2f);setPumpFlow(0,restriction,s);assert(a.valid&&a.percent==psmHostLastDemand);++boundaries;
                a=p.pressure(9,restriction,s.smoothedPressure,1,-.2f);setPumpPressure(9,restriction,s);assert(a.valid&&a.percent==psmHostLastDemand);++boundaries;
            }
        }
        assert(!PumpRegulation({0,.27f,-.2f,12.f}).perClick(3).valid);
        assert(!PumpRegulation({hz,NAN,-.2f,12.f}).perClick(3).valid);
    }
    std::cout<<"PASS: "<<comparisons<<" pump model and demand comparisons against compiled B03-patched legacy; "<<" all 48000 raw-demand comparisons exact; "<<boundaries<<" legacy sentinel/zero-flow boundary comparisons; "<<rejected<<" nonpositive per-click values rejected; elapsed-time and session/fault accounting tests passed\n";
}
