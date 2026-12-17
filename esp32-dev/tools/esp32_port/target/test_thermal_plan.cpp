#include "ThermalPlan.h"
#include <cassert>
#include <iostream>
using namespace gaggia::target;using namespace gaggia::control;
constexpr ThermalSettings cfg{93,140,11,2,3,100,2,4,true,true,900000000};
constexpr Policy policy{1,150,-.2f,12,100000,30000,15000,15000,60000000};
constexpr FillSettings fill{3000000,8000000,1000000,85,4};
int main(){
    // Legacy steady-state thermal decisions, strict pulse timing, idle/brew
    // inversions, steam threshold, cutoff and explicit release.
    ThermalPlan t(cfg);assert(t.step(0,ThermalMode::Idle,83,0,0).heat);assert(!t.step(1000,ThermalMode::Idle,93,0,0).heat);
    assert(!t.step(2000,ThermalMode::Idle,88,0,0).heat); // 75 ms * 1 off + 1
    assert(!t.step(77000,ThermalMode::Idle,88,0,0).heat);assert(t.step(78000,ThermalMode::Idle,88,0,0).heat);
    assert(t.step(115000,ThermalMode::Idle,88,0,0).heat);assert(!t.step(116000,ThermalMode::Idle,88,0,0).heat);
    assert(t.step(117000,ThermalMode::Brew,88,0,2).heat);assert(!t.step(118000,ThermalMode::Brew,93,0,2).heat);
    assert(!t.step(143000,ThermalMode::Brew,93,0,2).heat);assert(t.step(144000,ThermalMode::Brew,93,0,2).heat);
    assert(t.step(344000,ThermalMode::Brew,93,0,2).heat);assert(!t.step(345000,ThermalMode::Brew,93,0,2).heat);
    assert(!t.step(346000,ThermalMode::Brew,140,0,2).heat);
    auto s=t.step(347000,ThermalMode::Steam,130,1,0);assert(s.valid&&s.heat&&s.pump==3);
    s=t.step(348000,ThermalMode::Steam,140,2,0);assert(s.valid&&!s.heat&&!s.pump);
    s=t.step(349000,ThermalMode::Steam,130,12,0);assert(!s.heat&&!s.pump);
    s=t.step(900348000,ThermalMode::Steam,130,4,0);assert(s.steamTimedOut&&!s.heat&&!s.pump);
    s=t.step(900349000,ThermalMode::Steam,130,0,0);assert(s.steamTimedOut&&!s.heat&&!s.pump);
    t.step(900350000,ThermalMode::Off,130,0,0);s=t.step(900351000,ThermalMode::Steam,130,1,0);assert(s.heat&&s.pump==3&&!s.steamTimedOut);
    assert(!t.step(900350000,ThermalMode::Steam,130,0,0).valid);assert(!t.step(900352000,ThermalMode::Off,130,0,0).valid);
    ThermalSettings bad=cfg;bad.brewDivider=0;ThermalPlan invalid(bad);assert(!invalid.step(0,ThermalMode::Idle,90,0,0).valid);
    ThermalPlan nan(cfg);assert(!nan.step(0,ThermalMode::Idle,NAN,0,0).valid);
    auto tick=[](StartupFill& f,uint64_t now,float temp,float pressure,bool release=true,bool home=true,bool line=true,uint64_t age=0){return f.tick(now,{temp,now,true},{pressure,now-age,true},release,home,line);};
    StartupFill f(fill,policy);assert(tick(f,0,30,0).state==FillState::Waiting);assert(!tick(f,9000000,30,0,false).pump);assert(!tick(f,9005000,30,0,true,false).pump);
    assert(!tick(f,9010000,30,0).pump);
    auto a=tick(f,12010000,30,0);assert(a.state==FillState::Filling&&a.pump==35&&a.valve);
    assert(tick(f,13010000,30,0).pump==35);assert(tick(f,13015000,30,0,true,true,true,5000).pump==35);
    a=tick(f,13020000,30,0);assert(a.state==FillState::Complete&&!a.pump&&!a.valve&&a.reason==FillEnd::Stable);
    StartupFill warm(fill,policy);assert(tick(warm,0,90,0).reason==FillEnd::Warm);
    StartupFill timed(fill,policy);tick(timed,0,30,0);assert(tick(timed,3000000,30,0).pump==35);
    for(uint64_t n=4000000;n<8000000;n+=10000)assert(tick(timed,n,30,(n%20000)?1.f:0.f).state==FillState::Filling);
    a=tick(timed,8000000,30,0);assert(a.state==FillState::Complete&&a.reason==FillEnd::Timed&&!a.pump&&!a.valve);
    for(unsigned fault=1;fault<5;++fault){StartupFill x(fill,policy);tick(x,0,30,0);assert(tick(x,3000000,30,0).pump==35);uint64_t now=3010000;bool release=true,home=true,line=true;float p=0;uint64_t age=0;
        switch(fault){case 0:release=false;break;case 1:home=false;break;case 2:line=false;break;case 3:p=5;break;case 4:age=40000;break;}
        auto b=tick(x,now,30,p,release,home,line,age);assert(b.state==FillState::Fault&&!b.pump&&!b.valve);assert(tick(x,now+1000,30,0).state==FillState::Fault);}
    StartupFill paused(fill,policy);tick(paused,0,30,0);assert(tick(paused,3000000,30,0).pump==35);
    assert(tick(paused,3500000,30,0,false).state==FillState::Waiting);assert(!tick(paused,20000000,30,0,false).pump);
    assert(tick(paused,20005000,30,0).pump==35);assert(tick(paused,20505000,30,0,false).state==FillState::Waiting);
    assert(tick(paused,30000000,30,0).pump==35);assert(tick(paused,34000000,30,0).reason==FillEnd::Timed);
    std::cout<<"PASS: thermal wave timing, steam thresholds and timeout/release, zero-rise routine fill, bounded normal timeout, held startup, bounded interrupted fill and four fault cases\n";
}
