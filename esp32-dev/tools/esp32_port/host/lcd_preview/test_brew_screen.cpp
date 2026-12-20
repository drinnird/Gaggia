#include "BrewScreenState.h"
#include <cassert>
#include <iostream>
using namespace gaggia::lcd_preview;
int main(){
    unsigned cases=0;for(int fresh=0;fresh<2;++fresh)for(int fault=0;fault<2;++fault)for(int reset=0;reset<2;++reset)for(int heat=0;heat<2;++heat)for(int t=80;t<=105;++t){BoilerStatus b{bool(fresh),bool(fault),bool(reset),bool(heat),float(t),92};auto r=readiness(b,.5f);if(r==Readiness::Ready)assert(fresh&&!fault&&!reset&&!heat&&t==92);if(r==Readiness::Warming)assert(fresh&&!fault&&!reset&&heat&&t<92);if(fault)assert(r==Readiness::Fault);++cases;}
    assert(readiness({true,false,false,false,NAN,92},.5f)==Readiness::Unavailable);
    unsigned saves=0;auto save=[&](StopTargets){++saves;return true;};auto fail=[](StopTargets){return false;};
    BrewScreenState s({100,200,120});assert(s.armed()==StopOn::None);assert(!s.edit(StopOn::Time,false));assert(s.edit(StopOn::Time,true));assert(!s.adjust(0));assert(!s.adjust(121));assert(s.adjust(35));assert(s.saved().seconds==30&&saves==0);assert(!s.done(true,false,fail));assert(s.screen()==Screen::StopEdit);assert(s.done(true,false,save));assert(s.saved().seconds==35&&s.armed()==StopOn::Time&&saves==1);
    assert(s.edit(StopOn::Time,true));assert(s.adjust(45));assert(s.off(true));assert(s.saved().seconds==35&&s.armed()==StopOn::None&&saves==1);
    assert(s.edit(StopOn::Weight,true));assert(s.adjust(42));assert(s.done(true,false,save));assert(s.saved().weightG==42&&s.armed()==StopOn::None);
    assert(s.edit(StopOn::Volume,true));assert(s.adjust(65));assert(s.done(true,false,save));assert(!s.select(BrewChoice::ManualPressure,NAN,12,true));assert(!s.select(BrewChoice::ManualPressure,13,12,true));assert(s.select(BrewChoice::ManualPressure,6,12,true));assert(s.observedShotStart(1,false));assert(s.shot().stop==StopOn::Volume&&s.shot().target==65&&s.shot().manualTarget==6);assert(!s.select(BrewChoice::ManualFlow,2,8,true));assert(!s.edit(StopOn::Time,true));assert(!s.observedShotEnd(2,true));assert(s.observedShotEnd(1,false));assert(!s.prepareRinse(true));assert(s.observedRelease());assert(s.prepareRinse(true));assert(s.observedRinseStart());assert(!s.home(true));assert(s.observedRinseEnd());assert(s.retainedShot()==1);assert(s.home(true));assert(s.armed()==StopOn::None);assert(!s.observedShotStart(1,true));assert(s.observedShotStart(2,true));assert(s.shot().stop==StopOn::None);s.fault();assert(!s.home(true));
    BrewScreenState reboot({100,200,120},s.saved());assert(reboot.saved().volumeMl==65&&reboot.armed()==StopOn::None);
    assert(reboot.edit(StopOn::Weight,true));assert(reboot.done(true,true,save));assert(reboot.edit(StopOn::Time,true));assert(reboot.adjust(55));assert(reboot.observedShotStart(1,false));assert(reboot.shot().stop==StopOn::None&&reboot.saved().seconds==35);
    std::cout<<"Brew UI state: "<<cases<<" readiness combinations; Done-only save, failure, Off, unsupported weight, manual selection, latched shot, reset, rinse retention and reboot defaults passed (host only).\n";
}
