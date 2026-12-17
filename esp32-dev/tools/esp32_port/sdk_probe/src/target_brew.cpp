// Compile/link the portable integration using a private synthetic shadow pump.
// No device setup, physical output, actual ISR or task execution.
#include <Arduino.h>
#include <esp_timer.h>
#include "../../target/BrewControl.h"
extern "C" __attribute__((noinline)) unsigned gaggia_brew_link_check(){
    using namespace gaggia::target;
    const uint64_t now=static_cast<uint64_t>(esp_timer_get_time());
    const gaggia::control::Policy policy{1,150,-.2f,12,100000,30000,15000,15000,60000000};
    ShadowPump sh;sh.reset(now);
    for(unsigned k=1;k<=33;++k)sh.edge(now+k*16667ULL,[](uint64_t){return true;});
    const uint64_t ready=now+33*16667ULL;
    BrewControl brew(policy,{60,.27f,-.2f,12},50000,100000);
    BrewCommand c{{false,true,false,false,0,0,0},2,0,4};
    SessionInput i{{93,ready,true},{3,ready,true},Selection::None,true,false,false,false};
    brew.tick(ready,i,c,sh);
    i.selection=Selection::Brew;i.rawReleased=false;
    brew.tick(ready+1000,i,c,sh);
    return static_cast<unsigned>(brew.state())+static_cast<unsigned>(brew.estimate().valid);
}
