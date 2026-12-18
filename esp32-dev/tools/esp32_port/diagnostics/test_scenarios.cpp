// Virtual-time integration tests. No real I/O, no physics or RTOS emulation.
#include "../control/ControlPrimitives.h"
#include "../control/ServicePrimitives.h"
#include "../control/NextionIntake.h"
#include "../psm/PumpTimingModel.h"
#include <cassert>
#include <iostream>
#include <limits>
#include <string_view>
using namespace gaggia::control;
using namespace gaggia::simulation;
using gaggia::simulation::PumpTimingModel;
// Synthetic limits for this harness only. Never use these to operate a machine.
constexpr Policy policy{1,150,-1,12,120000,25000,15000,10000,1000000};
enum class Scenario { Normal, Stop, PressureLoss, TempLoss, BadPressure, ControlStall, LineLoss, TimerFailure, DisplayLoss, FlashRequest, InvalidDemand };
const char* names[]={"normal","local_stop","pressure_stale","temperature_stale","pressure_overrange","control_stall","line_loss","timer_failure","display_absent","flash_request","invalid_demand"};
struct Result { unsigned edges=0, gates=0; uint64_t firstOff=0; bool fault=false; };
Result simulate(unsigned rate, Scenario scenario) {
    LineTiming timing{}; assert(timingFor(rate,timing));
    Supervisor supervisor(policy); PumpTimingModel pump; StorageArbiter storage;
    DisplayStartup display; Periodic control,pressure,temp;
    assert(control.start(0,1000)); assert(pressure.start(0,10000)); assert(temp.start(0,70000));
    Inputs input{{93,0,true},{5,0,true},false,true,false};
    assert(supervisor.prepare(0,input)); assert(storage.beginMachine());
    assert(pump.configure(rate,0)); assert(display.begin(0,20000));
    Grant grant{}; Result r; bool terminated=false; uint64_t nextEdge=timing.nominalUs;
    constexpr uint64_t inject=100000, finish=300000;
    // Advance in 1 us increments: ideal model of independently expiring gate.
    for(uint64_t now=1;now<=finish;++now){
        bool after=now>=inject;
        if(pressure.poll(now).due && !(after&&scenario==Scenario::PressureLoss)) input.pressure={after&&scenario==Scenario::BadPressure?13.f:5.f,now,true};
        if(temp.poll(now).due && !(after&&scenario==Scenario::TempLoss)) input.temperature={93,now,true};
        display.tick(now);
        if(now==100 && scenario!=Scenario::DisplayLoss) for(auto b:{0x88,0xff,0xff,0xff}) display.byte(now,static_cast<uint8_t>(b));
        if(now==inject && scenario==Scenario::FlashRequest){storage.requestSave();assert(!storage.beginFlash(false,false,false));}
        pump.advance(now);
        if(control.poll(now).due && !(after&&scenario==Scenario::ControlStall)){
            input.localEnable=true; input.stop=after&&scenario==Scenario::Stop;
            input.lineQualified=pump.fault()==gaggia::simulation::Fault::None;
            Demand demand{after&&scenario==Scenario::InvalidDemand?std::numeric_limits<float>::quiet_NaN():60.f,true,true};
            grant=supervisor.step(now,input,demand);
            if(!grant.allowed){pump.stop(now); terminated=true; if(!r.firstOff)r.firstOff=now;}
            else if(!terminated){
                assert(pump.authorize(now,grant.expires-now));
                assert(pump.command(now,static_cast<unsigned>(grant.demand.pump)));
            }
        }
        if(now==nextEdge){
            nextEdge+=timing.nominalUs;
            if(!(after&&scenario==Scenario::LineLoss)){
                auto e=pump.edge(now,!(after&&scenario==Scenario::TimerFailure));
                r.edges+=e.accepted; r.gates+=e.gate;
            }
        }
        if(pump.fault()!=gaggia::simulation::Fault::None){terminated=true;if(!r.firstOff)r.firstOff=now;}
        if(terminated)assert(!pump.gate());
        if(pump.gate()) {assert(!terminated);assert(atTime(grant,now).pump>0);assert(storage.owner()==Access::Machine);}
        if(after&&scenario==Scenario::ControlStall&&now>=inject+policy.maxLease) {assert(!pump.gate());assert(atTime(grant,now).pump==0);}
    }
    assert(r.gates>0);
    const bool expectedFault=scenario!=Scenario::Normal&&scenario!=Scenario::DisplayLoss&&scenario!=Scenario::FlashRequest;
    assert(terminated==expectedFault);r.fault=terminated;
    if(expectedFault){assert(r.firstOff>=inject&&r.firstOff<=finish);assert(!pump.gate());}
    if(scenario==Scenario::DisplayLoss)assert(display.status()==DisplayStatus::TimedOut);
    pump.stop(finish); assert(storage.endMachine(!pump.gate()));
    if(scenario==Scenario::FlashRequest){assert(storage.pending());assert(storage.beginFlash(true,true,false));assert(!storage.beginMachine());assert(storage.endFlash(true,true));}
    return r;
}
int main(){
    std::cout<<"rate,scenario,accepted_edges,commanded_gate_events,fault,first_off_us\n";
    unsigned count=0;
    for(unsigned rate:{50,60,100,120})for(unsigned i=0;i<sizeof(names)/sizeof(names[0]);++i){
        auto r=simulate(rate,static_cast<Scenario>(i));
        std::cout<<rate<<','<<names[i]<<','<<r.edges<<','<<r.gates<<','<<r.fault<<','<<r.firstOff<<'\n';++count;
    }
    std::cout<<"PASS: "<<count<<" virtual-time integrated scenarios (synthetic policies; no actual RTOS, machine physics, or electrical validation)\n";
}
