#pragma once
#include "MachineShadow.h"
#include <type_traits>
namespace gaggia::target {
// A single immutable value publication for display and future network readers.
// All measurements retain original timestamps. This is never a command channel.
enum class ShotEnd : uint8_t { None, Running, ProfileComplete, SwitchReleased, ModeChanged, Fault, Unknown };
struct LiveTelemetry {
    uint64_t captured=0,pressureAge=0,tempAge=0,shotUs=0,shotId=0;
    MachineView view{};control::Sample pressure{},temperature{};
    ShotEstimate shot{};bool shotAvailable=false,shotRunning=false;
    ShotEnd shotEnd=ShotEnd::None;
    uint8_t phase=255; // no phase: manual, idle, or unknown
    bool manual=false,committed=false;
};
static_assert(std::is_trivially_copyable<LiveTelemetry>::value,"mailbox value required");
class TelemetryCapture {
public:
    LiveTelemetry capture(uint64_t now,const MachineView& view,const MachineInput& in,const ShotEstimate& e,const control::Policy& policy,bool committed,uint8_t phase=255,bool manual=false){
        LiveTelemetry out{};out.captured=now;out.view=view;
        if(!committed||(haveTime_&&now<last_)){
            if(running_){end_=ShotEnd::Fault;if(now>=start_)elapsed_=now-start_;}
            running_=false;haveShot_=false;lastShot_={};out.shotId=id_;out.shotUs=elapsed_;out.shotEnd=end_;out.manual=manual_;return out;
        }
        haveTime_=true;last_=now;out.committed=true;out.pressureAge=policy.maxPressureAge;out.tempAge=policy.maxTempAge;
        if(control::usable(in.pressure,now,policy.maxPressureAge,policy.minPressure,policy.maxPressure))out.pressure=in.pressure;
        if(control::usable(in.temperature,now,policy.maxTempAge,policy.minTemperature,policy.maxTemperature))out.temperature=in.temperature;
        const bool running=view.mode==MachineMode::Brew;
        if(running&&!running_){if(id_!=UINT64_MAX)++id_;start_=now;elapsed_=0;lastShot_={};haveShot_=false;end_=ShotEnd::Running;manual_=manual;}
        if(running){
            elapsed_=now-start_;out.phase=manual_?255:phase;
            // Missing estimates are not zero or an actual scale measurement.
            if(e.valid&&std::isfinite(e.flow)&&e.flow>=0&&std::isfinite(e.weight)&&std::isfinite(e.water)&&e.water>=0){lastShot_=e;haveShot_=true;}
            else {lastShot_={};haveShot_=false;}
        }else if(running_){elapsed_=now-start_;end_=view.mode==MachineMode::ShotComplete?ShotEnd::ProfileComplete:
            view.mode==MachineMode::Recover||view.mode==MachineMode::Critical?ShotEnd::Fault:
            !in.brew?ShotEnd::SwitchReleased:in.steam?ShotEnd::ModeChanged:ShotEnd::Unknown;}
        if(view.mode==MachineMode::Recover||view.mode==MachineMode::Critical||view.mode==MachineMode::Startup){lastShot_={};haveShot_=false;}
        running_=running;out.shotRunning=running;out.shotUs=elapsed_;out.shot=lastShot_;out.shotAvailable=haveShot_;out.shotId=id_;out.shotEnd=end_;out.manual=manual_;return out;
    }
private:
    uint64_t last_=0,start_=0,elapsed_=0,id_=0;ShotEstimate lastShot_{};bool haveTime_=false,running_=false,haveShot_=false,manual_=false;ShotEnd end_=ShotEnd::None;
};
inline bool displayFresh(uint64_t now,const LiveTelemetry& s){return s.captured<=now&&now-s.captured<=500000;}
inline bool displaySample(uint64_t now,const control::Sample& s,uint64_t age){return age&&control::usable(s,now,age,-10000,10000);}
}
