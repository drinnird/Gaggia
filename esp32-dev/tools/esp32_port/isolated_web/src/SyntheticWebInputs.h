#pragma once
// Shared isolated UI fixture: synthetic data and logical pump only. No device
// drivers, sensor acquisition, physical time/line events or GPIO authority.
#include "../../target/MonitorApi.h"
#include "../../target/ShadowTransaction.h"
namespace gaggia::webbench {
using namespace gaggia::target;
using namespace gaggia::simulation;
inline constexpr PhaseLimits limits{12,12,100,200,180000,85,98};
inline MachineSettings config(){return {{1,170,-.2f,12,150000,30000,20000,20000,180000000},{60,.27f,-.2f,12},50000,120000,limits,{93,140,11,2,3,100,2,4,true,true,900000000},{3000000,8000000,1000000,85,4},50000};}
inline bool enterIdle(MachineShadow& machine){
    ShadowPump pump;LineTiming timing{};if(!pump.reset(0)||!timingFor(60,timing))return false;
    uint64_t now=0;for(unsigned i=0;i<33;++i){now+=timing.nominalUs;pump.edge(now,[](uint64_t){return true;});}
    uint64_t edge=now+timing.nominalUs,alarm=UINT64_MAX,ctl=now;
    for(unsigned i=0;i<100000&&machine.view().mode!=MachineMode::Idle;++i){
        now=std::min({edge,alarm,ctl});
        if(now==alarm){pump.expired(now);alarm=UINT64_MAX;}
        if(now==edge){pump.edge(now,[](uint64_t){return true;});if(pump.stats().pending)alarm=now+timing.gateUs;edge+=timing.nominalUs;}
        if(now==ctl){MachineInput input{{92,now,true},{3,now,true},Selection::None,false,false};ShadowTransaction tx(now,pump.stats());machine.tick(now,input,tx);if(!tx.commit(now,20000,pump))return false;ctl+=5000;}
        if(pump.stats().fault!=ShadowFault::None)return false;
    }
    return machine.view().mode==MachineMode::Idle;
}
inline bool seedTrace(uint64_t base,SharedTrace<64>& trace,LiveTelemetry& latest){
    if(base>UINT64_MAX-6000000)return false;
    for(unsigned i=0;i<=30;++i){LiveTelemetry v{};v.captured=base+i*200000;v.shotUs=i*200000;v.shotId=1;v.committed=true;v.shotRunning=i<30;v.shotEnd=i<30?ShotEnd::Running:ShotEnd::ProfileComplete;v.phase=0;v.view.mode=i<30?MachineMode::Brew:MachineMode::ShotComplete;v.view.grant={{0,i<30&&i%5==0,false},v.captured,v.captured+5000,true};v.pressureAge=500000;v.tempAge=500000;v.pressure={8.5f,v.captured,true};v.temperature={93.2f,v.captured,true};v.shotAvailable=true;v.shot.valid=true;v.shot.flow=2.5f;v.shot.water=float(i);v.shot.weight=float(i)*.6f;if(!trace.consume(v.captured,v))return false;latest=v;}
    return true;
}
inline void refreshSample(uint64_t now,LiveTelemetry& latest){latest.captured=now;latest.pressure.time=latest.temperature.time=now;}
}
