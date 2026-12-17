#pragma once
#include "ShotTrace.h"
namespace gaggia::target {
// Fixed schema, no user-controlled strings, no HTML, no actuator commands.
// Bounded encoder for Core-0 service owner, not an HTTP endpoint.
inline const char* modeName(MachineMode v){switch(v){case MachineMode::Startup:return "startup";case MachineMode::Idle:return "idle";case MachineMode::Brew:return "brew";case MachineMode::Steam:return "steam";case MachineMode::HotWater:return "hot_water";case MachineMode::ShotComplete:return "shot_complete";case MachineMode::WaitBrewRelease:return "wait_brew_release";case MachineMode::WaitRelease:return "wait_release";case MachineMode::Recover:return "recover";case MachineMode::Critical:return "critical";case MachineMode::Storage:return "storage";}return "unknown";}
inline const char* shotEndName(ShotEnd e){switch(e){case ShotEnd::None:return "none";case ShotEnd::Running:return "running";case ShotEnd::ProfileComplete:return "profile_complete";case ShotEnd::SwitchReleased:return "switch_released";case ShotEnd::ModeChanged:return "mode_changed";case ShotEnd::Fault:return "fault";case ShotEnd::Unknown:return "unknown";}return "unknown";}
inline const char* faultName(MachineFault f){switch(f){case MachineFault::None:return "none";case MachineFault::Sensor:return "sensor";case MachineFault::Timing:return "timing";case MachineFault::Pump:return "pump";case MachineFault::Planner:return "planner";case MachineFault::Configuration:return "configuration";case MachineFault::Stop:return "stop";}return "unknown";}
inline void jsonNumber(char (&out)[24],bool valid,float value){
    if(valid&&std::isfinite(value)&&std::fabs(value)<=1000000){int n=std::snprintf(out,sizeof out,"%.3f",double(value));if(n>0&&size_t(n)<sizeof out)return;}std::strcpy(out,"null");
}
inline bool jsonDone(int n,char* out,size_t cap){if(n<0||size_t(n)>=cap){out[0]=0;return false;}return true;}
inline bool telemetryJson(uint64_t now,const LiveTelemetry* s,char* out,size_t cap){
    if(!out||!cap)return false;
    if(!s||!displayFresh(now,*s))return jsonDone(std::snprintf(out,cap,"{\"schema\":1,\"fresh\":false}"),out,cap);
    char p[24],t[24],f[24],w[24],v[24],pump[24];
    jsonNumber(p,s->committed&&displaySample(now,s->pressure,s->pressureAge),s->pressure.value);
    jsonNumber(t,s->committed&&displaySample(now,s->temperature,s->tempAge),s->temperature.value);
    const bool estimated=s->committed&&s->shotAvailable&&s->shot.valid;
    jsonNumber(f,estimated&&s->shot.flow>=0,s->shot.flow);jsonNumber(w,estimated,s->shot.weight);jsonNumber(v,estimated&&s->shot.water>=0,s->shot.water);
    const auto& g=s->view.grant;
    jsonNumber(pump,s->committed&&(!g.allowed||(g.issued<=now&&now<g.expires&&g.demand.pump>=0&&g.demand.pump<=100)),g.allowed?g.demand.pump:0.f);
    int n=std::snprintf(out,cap,"{\"schema\":1,\"fresh\":true,\"age_us\":%llu,\"mode\":\"%s\",\"fault\":\"%s\",\"pressure_bar\":%s,\"temperature_c\":%s,\"estimated_flow_ml_s\":%s,\"estimated_weight_g\":%s,\"estimated_water_ml\":%s,\"logical_pump_pct\":%s,\"shot_id\":\"%llu\",\"shot_elapsed_us\":%llu,\"shot_state\":\"%s\",\"pressure_held\":%s}",static_cast<unsigned long long>(now-s->captured),modeName(s->view.mode),faultName(s->view.fault),p,t,f,w,v,pump,static_cast<unsigned long long>(s->shotId),static_cast<unsigned long long>(s->shotUs),shotEndName(s->shotEnd),s->view.pressureHeld?"true":"false");
    return jsonDone(n,out,cap);
}
inline bool traceSummaryJson(uint64_t now,const TraceSummary& s,char* out,size_t cap){
    if(!out||!cap)return false;
    char w[24],v[24];jsonNumber(w,s.finalEstimateAvailable,s.finalWeight);jsonNumber(v,s.finalEstimateAvailable,s.finalWater);
    const bool live=s.end==ShotEnd::Running&&s.lastObserved<=now&&now-s.lastObserved<=500000;
    int n=std::snprintf(out,cap,"{\"schema\":1,\"shot_id\":\"%llu\",\"state\":\"%s\",\"live\":%s,\"elapsed_us\":%llu,\"count\":%u,\"first_ordinal\":\"%llu\",\"missed_slots\":%llu,\"late_start\":%s,\"manual\":%s,\"last_estimated_weight_g\":%s,\"last_estimated_water_ml\":%s}",static_cast<unsigned long long>(s.id),shotEndName(s.end),live?"true":"false",static_cast<unsigned long long>(s.elapsedUs),unsigned(s.count),static_cast<unsigned long long>(s.discarded),static_cast<unsigned long long>(s.missedSlots),s.lateStart?"true":"false",s.manual?"true":"false",w,v);
    return jsonDone(n,out,cap);
}
}
