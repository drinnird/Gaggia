#pragma once
#include "MachineShadow.h"
#include <type_traits>
namespace gaggia::target {
// A single immutable value publication for display and future network readers.
// All measurements retain original timestamps. This is never a command channel.
enum class ShotEnd : uint8_t { None, Running, ProfileComplete, SwitchReleased, ModeChanged, Fault, Unknown };
// Identity is frozen at shot start, not read back from the mutable catalog.
// This is provenance only: an estimator timestamp is not proof of a qualified
// sample, phase-local hydraulic flow, or bypass exclusion.
struct ShotSource {
    uint64_t flowStampUs=0;
    uint32_t recipeId=0,recipeRevision=0,phaseElapsedMs=0;
    bool adaptive=false,phaseKnown=false;
};
inline bool sameRecipe(const ShotSource& a,const ShotSource& b){return a.recipeId==b.recipeId&&a.recipeRevision==b.recipeRevision&&a.adaptive==b.adaptive;}
struct AdaptiveRuntimeFrame {
    AdaptiveRunPlan plan{};FlowPhaseSource flow{};uint32_t previousPhaseMs=0;
};
struct LiveTelemetry {
    uint64_t captured=0,pressureAge=0,tempAge=0,shotUs=0,shotId=0;
    MachineView view{};control::Sample pressure{},temperature{};
    ShotEstimate shot{};bool shotAvailable=false,shotRunning=false;
    ShotEnd shotEnd=ShotEnd::None;
    uint8_t phase=255; // no phase: manual, idle, or unknown
    bool manual=false,committed=false;
    ShotSource source{};AdaptiveRuntimeFrame adaptiveFrame{};
    // Current selection and idle setpoint, independent of the retained shot identity.
    uint32_t selectedId=0,selectedRevision=0;float idleTarget=0,brewOffset=0;bool selectedManual=false,temporaryConsumed=false,switchesReleased=false;
    // Local delivery commissioning receipt. Actual timing-owner count, not
    // a measured hydraulic volume/current and never populated by synthetic runs.
    CountSnapshot deliveryCount{};uint32_t deliveryCalibrationRevision=0;
    AutoStopMode armedStopMode=AutoStopMode::None;uint32_t armedStopValue=0;
};
inline float displayedBrewOffset(const LiveTelemetry& s){return s.view.mode==MachineMode::Steam||s.view.mode==MachineMode::HotWater?0:s.brewOffset;}
inline float displayedTemperature(const LiveTelemetry& s){return s.temperature.value-displayedBrewOffset(s);}
static_assert(std::is_trivially_copyable<LiveTelemetry>::value,"mailbox value required");
class TelemetryCapture {
public:
    // Read-only post-commit machine adapter; no estimation or command calls.
    LiveTelemetry captureMachine(uint64_t now,const MachineShadow& machine,const MachineInput& in,bool committed,uint32_t id,uint32_t revision){
        const auto view=machine.view();ShotSource source{};
        if(committed&&view.mode==MachineMode::Brew&&!machine.manualSelected()){
            source={machine.flowStamp(),id,revision,machine.phaseElapsedMs(),machine.adaptiveSelected(),true};
        }
        auto e=machine.estimate();if(running_&&view.mode!=MachineMode::Brew&&view.mode!=MachineMode::Critical&&view.mode!=MachineMode::Recover)e=machine.completedEstimate();
        auto out=capture(now,view,in,e,machine.telemetryPolicy(),committed,static_cast<uint8_t>(machine.phase()),machine.manualSelected(),source);
        out.deliveryCalibrationRevision=machine.deliveryCalibrationRevision();out.selectedId=id;out.selectedRevision=revision;out.idleTarget=machine.idleTemperature();out.brewOffset=machine.brewTemperatureOffset();out.selectedManual=machine.manualSelected();out.temporaryConsumed=machine.temporaryConsumed();
        if(committed&&view.mode==MachineMode::Idle){out.armedStopMode=machine.armedStopMode();out.armedStopValue=machine.armedStopValue();}
        if(out.shotRunning&&out.source.adaptive&&out.source.phaseKnown&&out.source.recipeId){
            out.adaptiveFrame.plan=AdaptiveRunPlan::fromSelected(machine.selectedProgram(),machine.phaseLimits());
            if(out.source.flowStampUs)out.adaptiveFrame.flow=machine.flowPhase();
            out.adaptiveFrame.previousPhaseMs=machine.previousPhaseElapsedMs();
        }
        return out;
    }
    LiveTelemetry capture(uint64_t now,const MachineView& view,const MachineInput& in,const ShotEstimate& e,const control::Policy& policy,bool committed,uint8_t phase=255,bool manual=false,ShotSource source={}){
        LiveTelemetry out{};out.captured=now;out.view=view;
        if(!source.recipeId||!source.recipeRevision)source.recipeId=source.recipeRevision=0;
        if(!committed||(haveTime_&&now<last_)){
            if(running_){end_=ShotEnd::Fault;if(now>=start_)elapsed_=now-start_;}
            running_=false;haveShot_=false;lastShot_={};source_.flowStampUs=0;source_.phaseKnown=false;source_.phaseElapsedMs=0;out.shotId=id_;out.shotUs=elapsed_;out.shotEnd=end_;out.manual=manual_;out.source=source_;return out;
        }
        haveTime_=true;last_=now;out.committed=true;out.switchesReleased=!in.brew&&!in.steam&&!in.stop&&!in.inputFault&&in.selection==Selection::None;out.pressureAge=policy.maxPressureAge;out.tempAge=policy.maxTempAge;
        if(control::usable(in.pressure,now,policy.maxPressureAge,policy.minPressure,policy.maxPressure))out.pressure=in.pressure;
        if(control::usable(in.temperature,now,policy.maxTempAge,policy.minTemperature,policy.maxTemperature))out.temperature=in.temperature;
        const bool running=view.mode==MachineMode::Brew;
        if(running&&!running_){if(id_!=UINT64_MAX)++id_;start_=now;elapsed_=0;lastShot_={};haveShot_=false;end_=ShotEnd::Running;manual_=manual;source_=manual?ShotSource{}:source;source_.phaseKnown=false;source_.phaseElapsedMs=0;source_.flowStampUs=0;sourceConsistent_=true;}
        if(running){
            elapsed_=now-start_;out.phase=manual_?255:phase;
            if(manual!=manual_||(!manual_&&!sameRecipe(source_,source)))sourceConsistent_=false;
            source_.phaseKnown=sourceConsistent_&&!manual_&&source.phaseKnown&&phase<Program::Capacity;
            source_.phaseElapsedMs=source_.phaseKnown?source.phaseElapsedMs:0;
            // Missing estimates are not zero or an actual scale measurement.
            if(e.valid&&std::isfinite(e.flow)&&e.flow>=0&&std::isfinite(e.weight)&&std::isfinite(e.water)&&e.water>=0){lastShot_=e;haveShot_=true;}
            else {lastShot_={};haveShot_=false;}
            source_.flowStampUs=sourceConsistent_&&!manual_&&haveShot_&&source.flowStampUs>=start_&&source.flowStampUs<=now?source.flowStampUs:0;
        }else if(running_){source_.flowStampUs=0;source_.phaseKnown=false;source_.phaseElapsedMs=0;elapsed_=now-start_;end_=view.mode==MachineMode::ShotComplete?ShotEnd::ProfileComplete:
            view.mode==MachineMode::Recover||view.mode==MachineMode::Critical?ShotEnd::Fault:
            !in.brew?ShotEnd::SwitchReleased:in.steam?ShotEnd::ModeChanged:ShotEnd::Unknown;
            if(end_!=ShotEnd::Fault&&e.valid&&std::isfinite(e.flow)&&e.flow>=0&&std::isfinite(e.weight)&&std::isfinite(e.water)&&e.water>=0){lastShot_=e;haveShot_=true;}
        }
        if(view.mode==MachineMode::Recover||view.mode==MachineMode::Critical||view.mode==MachineMode::Startup){lastShot_={};haveShot_=false;}
        running_=running;out.shotRunning=running;out.shotUs=elapsed_;out.shot=lastShot_;out.shotAvailable=haveShot_;out.shotId=id_;out.shotEnd=end_;out.manual=manual_;out.source=source_;return out;
    }
private:
    ShotSource source_{};bool sourceConsistent_=true;
    uint64_t last_=0,start_=0,elapsed_=0,id_=0;ShotEstimate lastShot_{};bool haveTime_=false,running_=false,haveShot_=false,manual_=false;ShotEnd end_=ShotEnd::None;
};
inline bool displayFresh(uint64_t now,const LiveTelemetry& s){return s.captured<=now&&now-s.captured<=500000;}
inline bool displaySample(uint64_t now,const control::Sample& s,uint64_t age){return age&&control::usable(s,now,age,-10000,10000);}
}
