#include "SessionCoordinator.h"
#include <cassert>
#include <iostream>
using namespace gaggia::target; using namespace gaggia::control;
// Synthetic policy. Not a machine calibration or physical output test.
constexpr Policy p{1,150,-1,12,150000,25000,15000,10000,500000};
struct StubPump {
    ShadowStats st{};unsigned demand=0;bool reject=false;
    StubPump(){st.rate=60;}
    void poll(uint64_t){}
    ShadowStats stats()const{return st;}
    bool command(uint64_t,unsigned d,uint64_t){demand=d;st.logicalGate=d!=0&&!reject;return !d||!reject;}
};
SessionInput input(uint64_t t,Selection s=Selection::None,bool release=true){return {{93,t,true},{5,t,true},s,release,false,false,false};}
int main(){
    constexpr Demand d{60,true,true};
    ShadowHeater h;Grant g{d,100,200,true};assert(h.apply(g,100,300));assert(h.observe(199)&&!h.observe(200));assert(h.apply(g,100,150));assert(h.observe(149)&&!h.observe(148));
    for(auto mode:{Selection::Brew,Selection::Steam,Selection::HotWater}){
        StubPump pump;SessionCoordinator c(p);
        c.tick(0,input(0,mode,false),d,pump,10000);assert(c.state()==SessionState::WaitRelease&&!pump.demand);
        c.tick(1000,input(1000),d,pump,10000);assert(c.state()==SessionState::Ready);
        c.tick(2000,input(2000,mode,false),d,pump,6000);assert(c.state()==SessionState::Running&&pump.demand==60&&c.mode()==mode);
        assert(c.heatAt(2000));assert(c.demandAt(11999).pump==60&&c.demandAt(12000).pump==0);
        c.requestSave();assert(!c.beginFlash(2000,false,true,pump));
        auto i=input(3000,mode,false);i.completed=true;pump.st.pending=true;c.tick(3000,i,d,pump,10000);
        assert(c.state()==SessionState::Drain&&!pump.demand&&!c.heatAt(3000));
        c.tick(4000,input(4000,mode,false),d,pump,10000);assert(c.state()==SessionState::Drain);
        pump.st.pending=false;c.tick(5000,input(5000,mode,false),d,pump,10000);assert(c.state()==SessionState::WaitRelease);
        c.tick(6000,input(6000,mode,false),d,pump,10000);assert(!pump.demand);
        c.tick(7000,input(7000),d,pump,10000);assert(c.state()==SessionState::Ready);
        assert(!c.beginFlash(7001,true,true,pump));assert(!c.beginFlash(7000,true,false,pump));assert(c.beginFlash(7000,true,true,pump));
        c.tick(8000,input(8000,mode,false),d,pump,10000);assert(!pump.demand&&c.state()==SessionState::Flash);
        assert(!c.endFlash(false,true));assert(c.endFlash(true,false));
        c.tick(9000,input(9000,mode,false),d,pump,10000);assert(!pump.demand&&c.state()==SessionState::WaitRelease);
    }
    for(unsigned scenario=0;scenario<8;++scenario){
        StubPump pump;SessionCoordinator c(p);c.tick(0,input(0),d,pump,5000);c.tick(1000,input(1000,Selection::Brew,false),d,pump,5000);assert(pump.demand);
        auto i=input(2000,Selection::Brew,false);auto demand=d;uint64_t now=2000;
        switch(scenario){case 0:i.stop=true;break;case 1:i.pressure.valid=false;break;case 2:i.temperature.value=200;break;case 3:pump.st.fault=ShadowFault::AlarmLate;break;case 4:now=0;i=input(0,Selection::Brew,false);break;case 5:now=20000;i=input(now,Selection::Brew,false);break;case 6:demand.pump=0.5f;break;case 7:pump.reject=true;break;}
        c.tick(now,i,demand,pump,50000);assert(c.state()==SessionState::Faulted&&!pump.demand&&!c.heatAt(now));
        pump.st.fault=ShadowFault::None;pump.reject=false;c.tick(30000,input(30000),d,pump,40000);assert(c.state()==SessionState::Faulted&&!pump.demand);
    }
    // Exercise with actual portable shadow backend and qualified synthetic line.
    ShadowPump pump;assert(pump.reset(0));for(unsigned j=1;j<=33;++j)pump.edge(j*20000ULL,[](uint64_t){return true;});
    assert(pump.stats().rate==50);SessionCoordinator c(p);c.tick(660000,input(660000),d,pump,665000);c.tick(661000,input(661000,Selection::Brew,false),d,pump,665000);assert(c.state()==SessionState::Running);
    std::cout<<"PASS: shadow session sequencing, held switches, completion, storage exclusion, heater lease, 8 fault paths and real shadow model integration\n";
}
