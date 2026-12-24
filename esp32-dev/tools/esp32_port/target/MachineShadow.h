#pragma once
// Single-owner machine integration candidate. Logical outputs only. The caller
// serializes pump snapshots/commit; no GPIO, networking, flash or RTOS here.
#include "LegacyProgram.h"
#include "ThermalPlan.h"
#include "AdaptiveRelief.h"
#include "PumpMaintenanceControl.h"
#include <optional>
#include <algorithm>
namespace gaggia::target {
enum class MachineMode { Startup, Idle, Brew, Steam, HotWater, ShotComplete, WaitBrewRelease, WaitRelease, Recover, Critical, Storage, Rinse, PumpMaintenance };
enum class RinseState:uint8_t {Disarmed,Prepared,Active,ReleaseRequired};
enum class MachineFault { None, Sensor, Timing, Pump, Planner, Configuration, Stop };
struct MachineSettings {
    control::Policy policy; PumpCalibration calibration; uint64_t flowPeriod, maxFlowInterval; PhaseLimits phaseLimits;
    ThermalSettings thermal; FillSettings fill; uint64_t recoveryUs; AdaptiveReliefSettings adaptiveRelief{};bool requireLocalFill=false;
};
// Shared validation for the controller's live apply and pre-task restored setting.
// No caller may override the immutable safety envelope.
inline bool defaultBrewTemperatureAllowed(float target,const MachineSettings& s){
    return temperatureOverrideValid(target,s.phaseLimits)&&target!=-1&&target>s.policy.minTemperature&&target<s.policy.maxTemperature&&target<s.thermal.steamTemp&&s.adaptiveRelief.valid(target,s.policy.maxPressure);
}
struct MachineInput {
    control::Sample temperature{},pressure{}; Selection selection=Selection::None;
    bool brew=false,steam=false,stop=false,inputFault=false;
    // Display/connection state is telemetry only. No page controls the pump.
    bool displayOnline=false,networkOnline=false;
    // Set exclusively by the controller-owned local rinse intent, not by UI.
    RinseState rinse=RinseState::Disarmed;
    PumpMaintenanceIntent pumpMaintenance{};
};
struct MachineView {
    MachineMode mode=MachineMode::Startup; MachineFault fault=MachineFault::None;
    ReleaseNotice notice=ReleaseNotice::None; FillEnd fillEnd=FillEnd::None;
    bool steamTimedOut=false,pressureHeld=false,savePending=false,startupAwaitingFill=false;
    control::Grant grant{};
    ReliefView relief{}; ReliefDiagnostics reliefDiagnostics{};
    RinseState rinse=RinseState::Disarmed;bool rinseTimedOut=false;
};
class MachineShadow {
public:
    explicit MachineShadow(MachineSettings settings):s_(settings),fill_(s_.fill,s_.policy),thermal_(s_.thermal),adaptive_(s_.adaptiveRelief),brew_(s_.policy,s_.calibration,s_.flowPeriod,s_.maxFlowInterval,s_.phaseLimits),defaultBrewTemperature_(s_.thermal.brewTemp),brewOffset_(s_.thermal.brewOffset){
        if(!s_.policy.valid()||!s_.thermal.valid()||!s_.fill.valid()||!s_.recoveryUs||s_.policy.maxLease>30000||!s_.flowPeriod||!s_.maxFlowInterval||!s_.calibration.valid()||!s_.adaptiveRelief.valid(s_.thermal.brewTemp+brewOffset_,s_.policy.maxPressure)||s_.phaseLimits.temperatureMax+brewOffset_>=s_.thermal.steamTemp)critical(MachineFault::Configuration);
    }
    bool load(const Program& p){
        if(view_.mode!=MachineMode::Startup&&view_.mode!=MachineMode::Idle&&view_.mode!=MachineMode::WaitRelease)return false;
        if(!profileTemperatureAllowed(p)||!loadExecutionProgram(p,basketPrefill_))return false;
        sourceProgram_=p;loaded_=true;manual_=false;temporary_=temporaryConsumed_=false;return true;
    }
    bool loadTemporary(const Program& p){if(!load(p))return false;temporary_=true;return true;}
    bool temporaryConsumed()const{return temporary_&&temporaryConsumed_;}
    // Trusted local settings only; no remote start command. Selection changes
    // are idle-only, while a manual flow adjustment may occur during a pull.
    bool selectManual(float target,float restriction){
        if(view_.mode!=MachineMode::Startup&&view_.mode!=MachineMode::Idle&&view_.mode!=MachineMode::WaitRelease)return false;
        if(brew_.state()!=SessionState::Ready&&brew_.state()!=SessionState::WaitRelease)return false;
        if(!manualCommand(target,restriction))return false;
        manual_=true;temporary_=temporaryConsumed_=false;return true;
    }
    // Pressure selection uses the existing regulator, with an explicit
    // positive flow restriction and the same physical/session gates.
    bool selectManualPressure(float target,float flowLimit){
        if(view_.mode!=MachineMode::Startup&&view_.mode!=MachineMode::Idle&&view_.mode!=MachineMode::WaitRelease)return false;
        if(brew_.state()!=SessionState::Ready&&brew_.state()!=SessionState::WaitRelease)return false;
        BrewCommand c{};c.phase.pressureMode=true;c.target=target;c.restriction=flowLimit;
        if(!c.valid()||target<=0||flowLimit<=0||!std::isfinite(s_.phaseLimits.pressure)||!std::isfinite(s_.phaseLimits.flow)||target>s_.phaseLimits.pressure||target>s_.calibration.maxPressure||target>=s_.policy.maxPressure||flowLimit>s_.phaseLimits.flow)return false;
        manualCommand_=c;manual_=true;temporary_=temporaryConsumed_=false;return true;
    }
    bool adjustManual(float target,float restriction){return manual_&&!manualCommand_.phase.pressureMode&&view_.mode==MachineMode::Brew&&manualCommand(target,restriction);}
    // Shadow-only controller entry point, no UI or remote start authority.
    // Uses existing machine limits; cannot extend the independent session limit.
    bool armAutomaticStop(AutoStopMode mode,uint32_t value,const MachineInput& in){
        if(view_.mode!=MachineMode::Idle||in.brew||in.steam||in.selection!=Selection::None||in.stop||in.inputFault)return false;
        if(mode==AutoStopMode::Time&&(uint64_t(value)*1000000>=s_.policy.maxSession||uint64_t(value)*1000>s_.phaseLimits.timeMs))return false;
        if(mode==AutoStopMode::Volume&&(!std::isfinite(s_.phaseLimits.water)||double(value)>s_.phaseLimits.water))return false;
        return brew_.armStop(mode,value,{value,value,s_.maxFlowInterval});
    }
    AutoStopMode armedStopMode()const{return brew_.armedStopMode();}
    uint32_t armedStopValue()const{return brew_.armedStopValue();}
    bool rinseCanPrepare()const{return view_.mode==MachineMode::Idle&&brew_.state()==SessionState::Ready&&released_&&!view_.relief.active&&!view_.relief.inhibitHeat;}
    void requestSave(){savePending_=true;}
    bool pressureCalibrationChanged(){if(view_.mode!=MachineMode::Storage)return false;lastPressure_={};haveReliefPressure_=false;reliefFilter_.reset();return true;}
    // Only from the same owner, after a tick that withdrew ALL demands. The
    // real flash worker must additionally prove actual I/O and outputs safe.
    template<class Pump> bool beginStorage(uint64_t now,const Pump& pump,bool safeToSuspend,bool startupPressure=false){
        const bool startup=startupPressure&&view_.mode==MachineMode::Startup&&view_.startupAwaitingFill&&!fillActive_;
        if(!savePending_||!safeToSuspend||(!startup&&view_.mode!=MachineMode::Idle&&view_.mode!=MachineMode::PumpMaintenance)||!released_||now!=last_||view_.grant.allowed||view_.relief.inhibitHeat||(brew_.state()!=SessionState::Ready&&!(startup&&brew_.state()==SessionState::WaitRelease))||!quiescent(pump))return false;
        storageFromStartup_=startup;if(startup){fillSawBrew_=false;fillSawRelease_=false;}savePending_=false;view_.mode=MachineMode::Storage;view_.savePending=false;return true;
    }
    bool endStorage(bool ioQuiescent,bool committed){
        if(view_.mode!=MachineMode::Storage||!ioQuiescent)return false;
        if(!committed)savePending_=true;
        view_.mode=storageFromStartup_?MachineMode::Startup:MachineMode::WaitRelease;storageFromStartup_=false;view_.savePending=savePending_;return true;
    }
    template<class Pump> void tick(uint64_t now,MachineInput in,Pump& pump,bool storageWindow=false,const ShadowAdaptiveInput* adaptiveInput=nullptr){
        pump.poll(now);view_.grant={};view_.relief={};view_.pressureHeld=false;view_.savePending=savePending_;view_.notice=ReleaseNotice::None;view_.steamTimedOut=steamLocked_;view_.startupAwaitingFill=false;
        view_.rinse=in.rinse;view_.rinseTimedOut=false;
        released_=!in.brew&&!in.steam&&in.selection==Selection::None;
        if(haveTime_&&now<last_){critical(MachineFault::Timing);off(now,pump);return;}
        const bool gap=haveTime_&&now-last_>s_.policy.maxControlGap;last_=now;haveTime_=true;
        if(view_.mode==MachineMode::Critical){adaptive_.cancel(now);off(now,pump);return;}
        if(view_.mode==MachineMode::Storage){adaptive_.cancel(now);off(now,pump);return;}
        if(in.stop){critical(MachineFault::Stop);off(now,pump);return;}
        if(in.inputFault||pump.stats().fault!=ShadowFault::None){critical(in.inputFault?MachineFault::Timing:MachineFault::Pump);off(now,pump);return;}
        if(gap&&(view_.mode==MachineMode::Brew||view_.mode==MachineMode::Steam||view_.mode==MachineMode::HotWater||view_.mode==MachineMode::Rinse||view_.mode==MachineMode::PumpMaintenance||(view_.mode==MachineMode::Startup&&fillActive_))){critical(MachineFault::Timing);off(now,pump);return;}
        const auto& p=s_.policy;
        if(control::usable(in.pressure,now,p.maxPressureAge,p.minPressure,p.maxPressure))lastPressure_=in.pressure;
        else if(view_.mode==MachineMode::Brew&&!in.pressure.valid&&in.pressure.failure==control::SampleFailure::Transport&&in.pressure.time>=lastPressure_.time&&in.pressure.time<=now&&control::usable(lastPressure_,now,p.maxPressureAge,p.minPressure,p.maxPressure)){
            in.pressure=lastPressure_;view_.pressureHeld=true;
        }else lastPressure_={};
        const bool healthy=control::usable(in.temperature,now,p.maxTempAge,p.minTemperature,p.maxTemperature)&&control::usable(in.pressure,now,p.maxPressureAge,p.minPressure,p.maxPressure);
        const bool line=pump.stats().rate!=0;
        // Persistent pressure smoothing, separate from per-shot estimator.
        // Only distinct fresh publications update the filter; never refresh a held sample.
        if(healthy&&!view_.pressureHeld&&(!haveReliefPressure_||in.pressure.time>reliefPressureTime_)){
            auto f=reliefFilter_.update(in.pressure.value);haveReliefPressure_=f.valid;reliefPressureTime_=in.pressure.time;
        }
        if(!healthy||!line){adaptive_.cancel(now);haveReliefPressure_=false;reliefFilter_.reset();}
        if(view_.mode==MachineMode::Startup){
            if(!released_)view_.notice=releaseNotice(switchMask(SwitchLayout::BrewSteam,in.brew,in.steam,false),false);
            // Cold-start fill on the physical build requires a deliberate local
            // brew ON/OFF gesture after a healthy, released observation.
            // No HTTP, display, startup-held switch or timer grants authority.
            if(s_.requireLocalFill&&!fillAuthorized_){
                if(!healthy||!line||in.steam){fillSawRelease_=false;fillSawBrew_=false;}
                else if(released_){if(fillSawBrew_)fillAuthorized_=true;else fillSawRelease_=true;}
                else if(fillSawRelease_&&in.brew&&in.selection==Selection::Brew)fillSawBrew_=true;
                view_.startupAwaitingFill=healthy&&line&&released_&&!fillAuthorized_&&in.temperature.value<=s_.fill.skipTemp;
                if(view_.startupAwaitingFill)view_.notice=ReleaseNotice::StartFill;
                else if(fillSawBrew_&&!released_)view_.notice=ReleaseNotice::ReleaseForFill;
                if(storageWindow&&view_.startupAwaitingFill){off(now,pump);return;}
            }
            if(s_.requireLocalFill&&fillAuthorized_&&(!released_||!healthy||!line)){critical(MachineFault::Stop);off(now,pump);return;}
            auto f=fill_.tick(now,in.temperature,in.pressure,released_,true,line,!s_.requireLocalFill||fillAuthorized_);view_.fillEnd=f.reason;fillActive_=f.state==FillState::Filling;
            if(f.state==FillState::Fault||(s_.requireLocalFill&&f.reason==FillEnd::Timed)){critical(MachineFault::Planner);off(now,pump);return;}
            if(f.state==FillState::Complete){view_.startupAwaitingFill=false;view_.notice=ReleaseNotice::None;view_.mode=MachineMode::Idle;}
            else {if(f.pump)apply(now,in,{float(f.pump),false,f.valve},pump);else off(now,pump);return;}
        }
        if(!healthy||!line){
            if(view_.mode!=MachineMode::Recover){view_.mode=MachineMode::Recover;view_.fault=MachineFault::Sensor;recoverSince_.reset();}
            if(brew_.state()==SessionState::Running)brew_.abort(now,pump);
            off(now,pump);recoverSince_.reset();return;
        }
        if(view_.mode==MachineMode::Recover){
            off(now,pump);
            if(!released_||!quiescent(pump)){recoverSince_.reset();view_.notice=releaseNotice(switchMask(SwitchLayout::BrewSteam,in.brew,in.steam,false),false);return;}
            if(!recoverSince_)recoverSince_=now;
            if(now-*recoverSince_<s_.recoveryUs)return;
            brew_.recover(p,s_.calibration,s_.flowPeriod,s_.maxFlowInterval);
            if(!brew_.installDeliveryCurve(deliveryCurve_)){critical(MachineFault::Configuration);return;}
            thermal_.step(now,ThermalMode::Off,in.temperature.value,in.pressure.value,0);steamLocked_=false;brewBlocked_=false;completedShot_=false;view_.fault=MachineFault::None;view_.mode=MachineMode::Idle;
        }
        // Maintenance never masquerades as a brew-switch edge. The native
        // owner has already checked independent local readiness and the
        // reviewed, counted stage. The machine repeats its own admission,
        // sensor/line and lease checks; heater and recipe engine stay off.
        if(in.pumpMaintenance.engaged||view_.mode==MachineMode::PumpMaintenance){
            adaptive_.cancel(now);rinseSince_.reset();
            const auto m=in.pumpMaintenance;
            if(!m.engaged||!released_||in.rinse!=RinseState::Disarmed){off(now,pump);if(view_.mode==MachineMode::PumpMaintenance)view_.mode=MachineMode::WaitRelease;return;}
            if((view_.mode!=MachineMode::Idle&&view_.mode!=MachineMode::PumpMaintenance)||brew_.state()!=SessionState::Ready){off(now,pump);return;}
            if(!thermal_.step(now,ThermalMode::Off,in.temperature.value,in.pressure.value,0).valid){critical(MachineFault::Planner);off(now,pump);return;}
            view_.mode=MachineMode::PumpMaintenance;
            if(storageWindow||!m.run){off(now,pump);return;}
            if(!m.demand||m.demand>100||!m.countCeiling||now>=m.deadline||pump.stats().activations>m.countCeiling){off(now,pump);view_.mode=MachineMode::WaitRelease;return;}
            // Preserve an already-armed final pulse until its acknowledgement.
            // The timing owner caps future activations independently.
            if(pump.stats().activations==m.countCeiling&&!pump.stats().pending){off(now,pump);return;}
            apply(now,in,{float(m.demand),false,true},pump,m.deadline-now);return;
        }
        // Ordinary group-head rinse, distinct from backflush/descale and a
        // shot. Legacy flushActivated opens the brew valve and runs the pump;
        // the same independent sensor, lease, line and session bounds apply.
        // Heat remains off throughout rinse. This path never calls brewTick,
        // changes the selected recipe, or records a second extraction trace.
        if(in.rinse!=RinseState::Disarmed||view_.mode==MachineMode::Rinse){
            adaptive_.cancel(now);
            if(!thermal_.step(now,ThermalMode::Off,in.temperature.value,in.pressure.value,0).valid){critical(MachineFault::Planner);off(now,pump);return;}
            if(in.rinse==RinseState::Disarmed){
                rinseSince_.reset();off(now,pump);
                if(quiescent(pump))view_.mode=released_?MachineMode::Idle:MachineMode::WaitRelease;
                return;
            }
            // A rinse cannot take ownership from a running/draining brew.
            if((view_.mode!=MachineMode::Idle&&view_.mode!=MachineMode::Rinse)||brew_.state()!=SessionState::Ready){
                rinseSince_.reset();off(now,pump);return;
            }
            view_.mode=MachineMode::Rinse;
            if(in.rinse!=RinseState::Active||!in.brew||in.steam||in.selection!=Selection::Brew){rinseSince_.reset();off(now,pump);return;}
            if(!rinseSince_){if(!quiescent(pump)){off(now,pump);return;}rinseSince_=now;}
            const auto elapsed=now-*rinseSince_;
            if(elapsed>=p.maxSession){view_.rinseTimedOut=true;off(now,pump);return;}
            apply(now,in,{100.f,false,true},pump,p.maxSession-elapsed);return;
        }
        rinseSince_.reset();
        if(s_.adaptiveRelief.enabled){
            const bool idle=view_.mode==MachineMode::Idle||view_.mode==MachineMode::ShotComplete||view_.mode==MachineMode::WaitBrewRelease||view_.mode==MachineMode::WaitRelease;
            const float target=idleTemperature()+brewOffset_;
            view_.relief=adaptive_.step(now,idle,released_&&idle,in.pressure.value,haveReliefPressure_?reliefFilter_.value():in.pressure.value,in.temperature.value,target,p.maxPressure,in.pressure.time,brewOffset_);
            if(view_.relief.inputInvalid){critical(MachineFault::Planner);off(now,pump);return;}
            if(idle&&view_.relief.inhibitHeat&&!released_){view_.mode=MachineMode::WaitRelease;off(now,pump);return;}
        }
        if(view_.mode==MachineMode::WaitRelease){
            if(!released_){view_.notice=releaseNotice(switchMask(SwitchLayout::BrewSteam,in.brew,in.steam,false),false);off(now,pump);return;}
            view_.mode=MachineMode::Idle;
        }
        if(!in.brew){brewBlocked_=false;completedShot_=false;}
        if(!in.steam)steamLocked_=false;
        view_.steamTimedOut=steamLocked_;
        // Only the brew sub-controller owns its session. When leaving it,
        // withdraw the old grant and drain pending timer acknowledgement.
        auto bs=brew_.state();
        if(bs==SessionState::Running&&in.selection!=Selection::Brew){
            if(in.brew){brewBlocked_=true;completedShot_=false;} // never silently resume an interrupted profile
            brewTick(now,brewInput(in,false),pump);off(now,pump);view_.mode=MachineMode::Idle;return;
        }
        if(bs==SessionState::Drain){brewTick(now,brewInput(in,false),pump);off(now,pump);return;}
        if(bs==SessionState::Faulted){critical(MachineFault::Planner);off(now,pump);return;}
        if(bs==SessionState::WaitRelease&&!in.brew){
            // Actual BREW switch released, even while steam is selected.
            // One preparation tick before any other mode takes ownership.
            brewTick(now,brewInput(in,false),pump);off(now,pump);return;
        }
        // Raw and debounced selections must agree before a mode can energize.
        const bool selectedBrew=in.selection==Selection::Brew&&in.brew&&!in.steam;
        const bool selectedSteam=in.selection==Selection::Steam&&!in.brew&&in.steam;
        const bool selectedWater=in.selection==Selection::HotWater&&in.brew&&in.steam;
        if(!selectedBrew&&bs==SessionState::Running){if(in.brew){brewBlocked_=true;completedShot_=false;}brewTick(now,brewInput(in,false),pump);off(now,pump);view_.mode=MachineMode::Idle;return;}
        const MachineMode desired=selectedWater?MachineMode::HotWater:selectedSteam?MachineMode::Steam:selectedBrew&&!brewBlocked_?MachineMode::Brew:in.brew&&!in.steam&&brewBlocked_?(completedShot_?MachineMode::ShotComplete:MachineMode::WaitBrewRelease):MachineMode::Idle;
        // Between modes: cancel previous demand, wait for outstanding pump
        // timer acknowledgement; normal steam/hot-water transitions do not
        // require both switches to be turned off.
        if(desired!=view_.mode&&(!quiescent(pump)||view_.mode==MachineMode::Steam||view_.mode==MachineMode::HotWater)){
            if(view_.mode==MachineMode::Steam)thermal_.step(now,ThermalMode::Off,in.temperature.value,in.pressure.value,0);
            off(now,pump);view_.mode=MachineMode::Idle;return;
        }
        view_.mode=desired;
        if(desired==MachineMode::Brew){
            if(temporaryConsumed()&&bs!=SessionState::Running){view_.mode=MachineMode::WaitRelease;view_.notice=ReleaseNotice::Brew;off(now,pump);return;}
            if(!loaded_&&!manual_){critical(MachineFault::Configuration);off(now,pump);return;}
            if(bs!=SessionState::Ready&&bs!=SessionState::Running){view_.mode=MachineMode::WaitRelease;view_.notice=ReleaseNotice::Brew;off(now,pump);return;}
            brewTick(now,brewInput(in,true),pump,adaptiveInput);
            if(brew_.state()==SessionState::Faulted){critical(MachineFault::Planner);off(now,pump);return;}
            if(brew_.state()!=SessionState::Running){brewBlocked_=true;completedShot_=true;view_.mode=MachineMode::ShotComplete;view_.notice=ReleaseNotice::ShotComplete;off(now,pump);return;}
            if(temporary_)temporaryConsumed_=true;
            auto d=brew_.demand(now);auto h=thermal_.step(now,ThermalMode::Brew,in.temperature.value,in.pressure.value,brew_.estimate().flow,brewTemperature()+brewOffset_);
            if(!h.valid){critical(MachineFault::Planner);off(now,pump);return;}
            d.heat=h.heat;
            // Nested brew already authorized the pump. Limit HEAT and valve
            // to the independent sensor/control envelope; never renew pump here.
            view_.grant=brew_.grant();view_.grant.demand=d;return;
        }
        if(desired==MachineMode::Steam){
            auto h=thermal_.step(now,ThermalMode::Steam,in.temperature.value,in.pressure.value,0);
            if(!h.valid){critical(MachineFault::Planner);off(now,pump);return;}
            steamLocked_|=h.steamTimedOut;view_.steamTimedOut=steamLocked_;
            if(steamLocked_){off(now,pump);return;}
            apply(now,in,{float(h.pump),h.heat,false},pump);return;
        }
        if(desired==MachineMode::HotWater){
            // Original hotWaterMode: closed brew valve, raw pump 80%, heat
            // below MAX_WATER_TEMP 105 C. Input temperature is offset-adjusted.
            thermal_.step(now,ThermalMode::Off,in.temperature.value,in.pressure.value,0);
            if(steamLocked_){off(now,pump);return;}
            const auto h=hotWaterPlan(in.temperature.value);
            if(!h.valid){critical(MachineFault::Planner);off(now,pump);return;}
            apply(now,in,{float(h.pump),h.heat,false},pump);return;
        }
        view_.steamTimedOut=steamLocked_;
        if(desired==MachineMode::ShotComplete)view_.notice=ReleaseNotice::ShotComplete;
        if(desired==MachineMode::WaitBrewRelease)view_.notice=ReleaseNotice::Brew;
        auto h=thermal_.step(now,ThermalMode::Idle,in.temperature.value,in.pressure.value,0,idleTemperature()+brewOffset_);
        if(!h.valid){critical(MachineFault::Planner);off(now,pump);return;}
        if(desired==MachineMode::Idle&&released_&&haveReliefPressure_){
            if(view_.relief.active){apply(now,in,{0,false,true},pump,view_.relief.remainingUs);return;}
            if(view_.relief.inhibitHeat){off(now,pump);return;}
        }
        if(desired==MachineMode::Idle&&released_&&savePending_&&storageWindow){off(now,pump);return;}
        apply(now,in,{0,h.heat&&!view_.relief.inhibitHeat,false},pump);
    }
    uint64_t maxPlanningUs()const{return s_.policy.maxControlGap;}
    void rejectCommit(){critical(MachineFault::Timing);}
    MachineView view()const{auto v=view_;v.reliefDiagnostics=adaptive_.diagnostics();return v;}
    ShotEstimate estimate()const{return brew_.estimate();}
    ShotEstimate completedEstimate()const{return brew_.completedEstimate();}
    const control::Policy& telemetryPolicy()const{return s_.policy;}
    size_t phase()const{return brew_.phase();}
    uint32_t phaseElapsedMs()const{return brew_.phaseElapsedMs();}
    uint64_t flowStamp()const{return brew_.flowStamp();}
    bool adaptiveSelected()const{return loaded_&&!manual_&&brew_.selectedProgram().adaptive.enabled();}
    bool manualSelected()const{return manual_;}
    // Same-owner read-only access; never expose a mutable recipe or pointer to
    // a service task. Telemetry copies only the compact adaptive descriptor.
    const Program& selectedProgram()const{return brew_.selectedProgram();}
    const PhaseLimits& phaseLimits()const{return s_.phaseLimits;}
    uint32_t previousPhaseElapsedMs()const{return brew_.previousPhaseElapsedMs();}
    FlowPhaseSource flowPhase()const{return brew_.flowPhase();}
    // Controller owner only; UI never writes these values directly.
    float defaultBrewTemperature()const{return defaultBrewTemperature_;}
    float steamTarget()const{return thermal_.steamTarget();}
    bool brewDeltaEnabled()const{return thermal_.brewDeltaEnabled();}
    float brewTemperatureOffset()const{return brewOffset_;}
    bool applyThermalPreferences(float steam,bool delta,const MachineInput& in,bool startup=false,float offset=-1){
        if(offset==-1)offset=brewOffset_;
        if(in.rinse!=RinseState::Disarmed||in.brew||in.steam||in.selection!=Selection::None||in.stop||in.inputFault)return false;
        if(startup){if(view_.mode!=MachineMode::Startup||haveTime_)return false;}
        else if(view_.mode!=MachineMode::Idle||brew_.state()!=SessionState::Ready)return false;
        // Never increase the configured steam ceiling or cross the policy
        // envelope. Keep all allowed brew/profile targets below steam target.
        if(!std::isfinite(steam)||steam<110||steam>140||steam>=s_.policy.maxTemperature||steam<=s_.policy.minTemperature||!std::isfinite(offset)||offset<0||offset>15||steam<=s_.phaseLimits.temperatureMax+offset||steam<=defaultBrewTemperature_+offset||!s_.adaptiveRelief.valid(defaultBrewTemperature_+offset,s_.policy.maxPressure))return false;
        if(!thermal_.setUserPreferences(steam,delta))return false;
        brewOffset_=offset;return true;
    }

    bool basketPrefillEnabled()const{return basketPrefill_;}
    bool applyBasketPrefill(bool enabled,const MachineInput& in,bool startup=false){
        if(in.rinse!=RinseState::Disarmed||in.brew||in.steam||in.selection!=Selection::None||in.stop||in.inputFault)return false;
        if(startup){if(view_.mode!=MachineMode::Startup||haveTime_)return false;}
        else if(view_.mode!=MachineMode::Idle||brew_.state()!=SessionState::Ready)return false;
        if(enabled==basketPrefill_)return true;
        if(loaded_&&!manual_&&!temporaryConsumed()&&!loadExecutionProgram(sourceProgram_,enabled))return false;
        basketPrefill_=enabled;return true;
    }
    // Called by the controller owner before tick, using this tick's raw inputs.
    // No change to immutable machine safety policy, selected program or other state.
    bool applyDefaultBrewTemperature(float target,const MachineInput& in){
        if(view_.mode!=MachineMode::Idle||in.brew||in.steam||in.selection!=Selection::None||in.stop||in.inputFault||brew_.state()!=SessionState::Ready)return false;
        if(!defaultBrewTemperatureAllowed(target,s_)||target+brewOffset_>=steamTarget()||!s_.adaptiveRelief.valid(target+brewOffset_,s_.policy.maxPressure))return false;
        defaultBrewTemperature_=target;return true;
    }
    // Only the pre-task boot owner or controller during the existing
    // output-off Storage handoff may replace a journal-verified curve.
    bool installDeliveryCurve(const PumpDeliveryCurve& curve){
        if(!((view_.mode==MachineMode::Startup&&!haveTime_)||view_.mode==MachineMode::Storage)||view_.grant.allowed)return false;
        if(!brew_.installDeliveryCurve(curve))return false;
        deliveryCurve_=curve;return true;
    }
    uint32_t deliveryCalibrationRevision()const{return deliveryCurve_.revision;}
    float idleTemperature()const{return loaded_&&!manual_&&(!temporaryConsumed()||view_.mode==MachineMode::Brew)&&brew_.selectedProgram().temperatureC!=-1?brew_.selectedProgram().temperatureC:defaultBrewTemperature_;}
    float brewTemperature()const{
        const auto i=brew_.phase();
        return loaded_&&!manual_&&i<brew_.selectedProgram().count&&brew_.selectedProgram().phases[i].temperatureC!=-1?brew_.selectedProgram().phases[i].temperatureC:idleTemperature();
    }
private:
    // Original Black Pill addFillBasketPhase(7): flow until pressure >0.1 bar.
    // Use the existing routine-fill deadline as an upper bound, abort on expiry,
    // and keep all shot/session/sensor limits in the normal brew engine.
    bool loadExecutionProgram(const Program& original,bool prefill){
        if(!prefill)return brew_.load(original);
        if(!original.count||original.count>=Program::Capacity||s_.phaseLimits.flow<7||s_.phaseLimits.pressure<0.1f)return false;
        const uint64_t budget=std::min<uint64_t>(s_.fill.timeoutUs/1000,s_.phaseLimits.timeMs);
        if(!budget)return false;
        Program p=original;
        for(size_t i=p.count;i>0;--i)p.phases[i]=p.phases[i-1];
        ++p.count;p.phases[0]={};p.phases[0].end=7.f;p.phases[0].stop.pressureAbove=0.1f;
        if(p.adaptive.enabled())++p.adaptive.learning;
        return brew_.load(p,uint32_t(budget));
    }
    bool profileTemperatureAllowed(const Program& p)const{
        if(!hasTemperatureOverrides(p))return true;
        const auto valid=[&](float t){return t==-1||(temperatureOverrideValid(t,s_.phaseLimits)&&t>s_.policy.minTemperature&&t<s_.policy.maxTemperature&&t<s_.thermal.steamTemp&&s_.adaptiveRelief.valid(t+brewOffset_,s_.policy.maxPressure)&&t+brewOffset_<steamTarget());};
        if(!valid(p.temperatureC)||p.count>p.Capacity)return false;
        for(size_t i=0;i<p.count;++i)if(!valid(p.phases[i].temperatureC))return false;
        return true;
    }
    bool manualCommand(float target,float restriction){
        BrewCommand c{};c.target=target;c.restriction=restriction;
        if(!c.valid()||!std::isfinite(s_.phaseLimits.flow)||s_.phaseLimits.flow<=0||target>s_.phaseLimits.flow||restriction>s_.calibration.maxPressure)return false;
        manualCommand_=c;return true;
    }
    template<class Pump> void brewTick(uint64_t now,SessionInput in,Pump& pump,const ShadowAdaptiveInput* adaptiveInput=nullptr){
        if(manual_)brew_.tickManual(now,in,manualCommand_,pump);else brew_.tick(now,in,pump,view_.pressureHeld,adaptiveInput);
    }
    static SessionInput brewInput(const MachineInput& in,bool active){return {in.temperature,in.pressure,active?Selection::Brew:Selection::None,!in.brew,false,false,false};}
    template<class Pump> static bool quiescent(const Pump& p){const auto s=p.stats();return !s.pending&&!s.logicalGate;}
    void critical(MachineFault why){view_.mode=MachineMode::Critical;view_.fault=why;view_.grant={};}
    template<class Pump> void off(uint64_t now,Pump& pump){view_.grant={};pump.command(now,0,0);}
    bool publish(uint64_t now,const MachineInput& in,control::Demand d,uint64_t maxSpan){
        const auto& p=s_.policy;const auto span=std::min({maxSpan,p.maxLease,p.maxTempAge-(now-in.temperature.time),p.maxPressureAge-(now-in.pressure.time)});
        if(!span||now>UINT64_MAX-span)return false;
        view_.grant={d,now,now+span,true};return true;
    }
    template<class Pump> void apply(uint64_t now,const MachineInput& in,control::Demand d,Pump& pump,uint64_t maxSpan=UINT64_MAX){
        if(!publish(now,in,d,maxSpan)){off(now,pump);return;}
        if(!pump.command(now,unsigned(d.pump),view_.grant.expires-now)){critical(MachineFault::Pump);off(now,pump);}
    }
    ShotFilter reliefFilter_{.6f,.1f}; uint64_t reliefPressureTime_=0; bool haveReliefPressure_=false;
    bool storageFromStartup_=false,fillSawRelease_=false,fillSawBrew_=false,fillAuthorized_=false;
    const MachineSettings s_; StartupFill fill_; ThermalPlan thermal_; AdaptiveRelief adaptive_; ProfileBrew brew_;
    float defaultBrewTemperature_,brewOffset_;PumpDeliveryCurve deliveryCurve_{};
    Program sourceProgram_{};bool basketPrefill_=false;
    BrewCommand manualCommand_{}; MachineView view_{};control::Sample lastPressure_{}; std::optional<uint64_t> recoverSince_,rinseSince_;
    uint64_t last_=0;bool haveTime_=false,released_=false,fillActive_=false,loaded_=false,manual_=false,temporary_=false,temporaryConsumed_=false,savePending_=false,brewBlocked_=false,completedShot_=false,steamLocked_=false;
};
}
