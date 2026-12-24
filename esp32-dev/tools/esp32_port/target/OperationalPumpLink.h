#pragma once
// Service/controller SPSC bridge. The controller owns all actuator grants,
// captures and stage timing. The service owns fitting, HTTP, local-panel
// confirmation and journal I/O. No flash or fitting occurs in the 5 ms loop.
#include "PumpMaintenanceSession.h"
#include "PumpMaintenanceControl.h"
#include "HmiSelectionBridge.h"
#include <atomic>
namespace gaggia::target::wizard {
struct OperationalPumpPolicy {
    bool reviewed=false,estimatorReviewed=false;
    Policy evidence{};
    unsigned edgeRate=0; // 0: use the existing qualified line detector
    std::array<unsigned,3> demands{};
    unsigned primeDemand=0;
    uint64_t primeClicks=0,hardClicks=0,stageUs=0,primeUs=0,sampleUs=0,settleUs=0,waitUs=0,sessionUs=0;
    float maxTemperature=0,referencePressure=0;
    static constexpr size_t StageCapacity=64;
    bool acceptsRate(unsigned detected,unsigned mainsHz)const{
        return (detected==mainsHz||detected==2*mainsHz)&&(!edgeRate||edgeRate==detected);
    }
    bool valid(const MachineSettings& m)const{
        const auto& p=m.policy;
        return reviewed&&estimatorReviewed&&p.valid()&&evidence.valid(m.calibration)&&
            (!edgeRate||acceptsRate(edgeRate,m.calibration.mainsHz))&&
            primeDemand&&primeDemand<=100&&demands[0]&&demands[0]<demands[1]&&demands[1]<demands[2]&&demands[2]<=100&&
            primeClicks&&primeClicks<=hardClicks&&hardClicks>=evidence.minClicks&&hardClicks<=evidence.maxClicks&&
            stageUs&&primeUs&&stageUs<=evidence.maxRunUs&&primeUs<=stageUs&&stageUs<=p.maxSession&&
            sampleUs>=20000&&sampleUs<=stageUs&&stageUs/sampleUs<=StageCapacity-2&&
            sampleUs<=evidence.maxIntervalUs&&p.maxControlGap<=evidence.maxIntervalUs-sampleUs&&
            evidence.maxPressureAgeUs<=p.maxPressureAge&&evidence.lowPressure>=p.minPressure&&evidence.highPressure<p.maxPressure&&
            finite(maxTemperature)&&maxTemperature>p.minTemperature&&maxTemperature<p.maxTemperature&&
            finite(referencePressure)&&referencePressure>=evidence.lowPressure&&referencePressure<=evidence.highPressure&&
            settleUs&&waitUs&&sessionUs>stageUs&&settleUs<sessionUs&&waitUs<=sessionUs;
    }
    bool makePlan(bool advanced,const PumpCalibration& base,const PumpCalibrationRegistry& registry,SequencePlan& p,bool verify=false,unsigned detected=0)const{
        const unsigned rate=detected?detected:edgeRate;
        if(!acceptsRate(rate,base.mainsHz)||!registry.matchesConfiguration(base,1,rate))return false;
        p={};p.mode=verify?Mode::VerifyVolume:advanced?Mode::GuidedVolume:Mode::QuickVolume;p.prime={primeDemand,primeClicks,primeClicks,primeUs};
        p.edgeRate=rate;p.baselineRevision=1;p.existingRevision=registry.observationRevision();p.settleUs=settleUs;p.waitUs=waitUs;p.maxSessionUs=sessionUs;p.verificationHardClicks=hardClicks;
        if(advanced){for(size_t i=0;i<3;++i){p.demands[i]=demands[i];p.volumeTraining[i]={demands[i],0,hardClicks,stageUs};p.holdouts[i].id=101+i;p.holdouts[i].hardClicks=hardClicks;p.holdouts[i].maxUs=stageUs;}return configureGuidedVolumes(p,base,evidence,referencePressure);}
        p.demands[0]=demands[1];p.training={demands[1],0,hardClicks,stageUs};p.holdouts[0].id=101;p.holdouts[0].hardClicks=hardClicks;p.holdouts[0].maxUs=stageUs;
        return verify?configureVerifyVolume(p,base,registry.observationModel(),evidence,referencePressure):configureQuickVolume(p,base,registry.observationModel(),evidence,referencePressure);
    }
};
struct PhysicalWizardStage {uint32_t session=0;uint64_t ticket=0;CountSnapshot initial{};uint64_t clicks=0,maxUs=0;unsigned demand=0;};
struct PhysicalWizardReceipt {
    uint32_t session=0;uint64_t ticket=0;CountSnapshot initial{};size_t size=0;
    std::array<FlowEvidenceWindow,OperationalPumpPolicy::StageCapacity> windows{};
};
struct PhysicalWizardStatus {
    uint32_t session=0;bool healthy=false,owned=false,off=false,failed=false;MachineMode mode=MachineMode::Startup;
    CountSnapshot count{};uint64_t ticket=0,clicks=0,target=0;
};
class OperationalPumpLink {
public:
    explicit OperationalPumpLink(const OperationalPumpPolicy& policy,unsigned mainsHz):p_(policy),mainsHz_(mainsHz){}
    // Service only. Session key is never reused during a boot.
    void engage(uint32_t id,unsigned rate){desiredRate_.store(rate,std::memory_order_relaxed);desired_.store(id,std::memory_order_release);heartbeat();}
    void release(){desired_.store(0,std::memory_order_release);}
    void heartbeat(){heartbeat_.fetch_add(1,std::memory_order_release);}
    bool stage(const PhysicalWizardStage& c){return stages_.put(c);}
    bool read(PhysicalWizardStatus& s){return status_.take(s);}
    bool receipt(PhysicalWizardReceipt& r){return receipts_.take(r);}
    // Controller only; called with the real coherent timing-owner snapshot.
    // `physical` means an installed, healthy physical sink, not shadow mode.
    PumpMaintenanceIntent step(uint64_t now,const MachineInput& in,const MachineView& view,const control::Policy& limits,
                               const ShadowStats& st,bool physical,bool outputsOff){
        const auto desired=desired_.load(std::memory_order_acquire),beat=heartbeat_.load(std::memory_order_acquire);
        if(beat!=lastBeat_){lastBeat_=beat;beatAt_=now;}
        if(desired!=session_){session_=desired;sessionRate_=desiredRate_.load(std::memory_order_relaxed);failed_=false;running_=finishing_=false;lastTicket_=0;started_=now;}
        const bool rateOk=p_.acceptsRate(st.rate,mainsHz_)&&(!session_||st.rate==sessionRate_);
        const bool healthy=physical&&!in.brew&&!in.steam&&!in.stop&&!in.inputFault&&in.selection==Selection::None&&in.rinse==RinseState::Disarmed&&
            view.fault==MachineFault::None&&st.fault==ShadowFault::None&&rateOk&&
            control::usable(in.temperature,now,limits.maxTempAge,limits.minTemperature,p_.maxTemperature)&&
            control::usable(in.pressure,now,std::min(limits.maxPressureAge,p_.evidence.maxPressureAgeUs),float(p_.evidence.lowPressure),float(p_.evidence.highPressure));
        const bool modeOk=view.mode==MachineMode::Idle||view.mode==MachineMode::PumpMaintenance||view.mode==MachineMode::Storage;
        const bool off=outputsOff&&!st.pending&&!st.logicalGate;
        const CountSnapshot count{now,st.activations,physical&&rateOk&&st.fault==ShadowFault::None,st.rate};
        if(session_&&(!healthy||!modeOk||now<started_||now-started_>=p_.sessionUs||now<beatAt_||now-beatAt_>500000))fail();
        PhysicalWizardStage cmd{};
        if(stages_.take(cmd)&&session_&&!failed_){
            // A queued old command never runs. The initial count/time was
            // taken on this controller, while the physical outputs were off.
            if(cmd.session!=session_||!cmd.ticket||cmd.ticket<=lastTicket_||running_||finishing_||view.mode!=MachineMode::PumpMaintenance||!off||
               !cmd.initial.valid||cmd.initial.edgeRate!=st.rate||cmd.initial.total!=st.activations||cmd.initial.timeUs>now||now-cmd.initial.timeUs>100000||
               !cmd.clicks||cmd.clicks>p_.hardClicks||cmd.initial.total>UINT64_MAX-cmd.clicks||!cmd.maxUs||cmd.maxUs>p_.stageUs||cmd.initial.timeUs>UINT64_MAX-cmd.maxUs||
               !cmd.demand||cmd.demand>100||!(cmd.demand==p_.primeDemand||cmd.demand==p_.demands[0]||cmd.demand==p_.demands[1]||cmd.demand==p_.demands[2]))fail();
            else {current_=cmd;lastTicket_=cmd.ticket;capture_.session=session_;capture_.ticket=cmd.ticket;capture_.initial=cmd.initial;capture_.size=0;previous_=cmd.initial;running_=true;}
        }
        const auto end=running_||finishing_?current_.initial.total+current_.clicks:0;
        if(running_&&!failed_){
            if(view.mode!=MachineMode::PumpMaintenance||now<previous_.timeUs||now-current_.initial.timeUs>current_.maxUs||st.activations<previous_.total||st.activations>end)fail();
            else {
                const bool done=st.activations==end&&!st.pending&&!st.logicalGate;
                if((done||now-previous_.timeUs>=p_.sampleUs)&&now>previous_.timeUs&&in.pressure.time>=previous_.timeUs){
                    // Merge a short terminal interval into the preceding
                    // actual sampling window when the reviewed maximum
                    // interval permits it. Avoid counting pulse quantization
                    // over a few milliseconds as a changed pump rate.
                    if(done&&capture_.size&&now-previous_.timeUs<p_.sampleUs/2){
                        const auto earlier=capture_.size>1?capture_.windows[capture_.size-2].count:capture_.initial;
                        if(now-earlier.timeUs<=p_.evidence.maxIntervalUs){--capture_.size;previous_=earlier;}
                    }
                    if(capture_.size==capture_.windows.size()||now-previous_.timeUs>p_.evidence.maxIntervalUs)fail();
                    else {capture_.windows[capture_.size++]={count,in.pressure};previous_=count;if(done){running_=false;finishing_=true;}}
                }else if(now-previous_.timeUs>p_.evidence.maxIntervalUs)fail();
                if(now-current_.initial.timeUs>=current_.maxUs&&running_)fail();
            }
        }
        // Publish completed evidence only after the actuator port confirms
        // all grants withdrawn and the final alarm acknowledged.
        if(finishing_&&!failed_&&off){if(st.activations!=end)fail();else if(receipts_.put(capture_))finishing_=false;}
        PhysicalWizardStatus report{session_,healthy,view.mode==MachineMode::PumpMaintenance,off,failed_,view.mode,count,lastTicket_,0,0};
        if(lastTicket_&&st.activations>=current_.initial.total){report.clicks=st.activations-current_.initial.total;report.target=current_.clicks;}
        (void)status_.put(report);
        if(!session_||failed_)return {};
        return {true,running_,running_?current_.demand:0,running_?current_.initial.timeUs+current_.maxUs:0,running_?end:0};
    }
private:
    void fail(){failed_=true;running_=finishing_=false;}
    const OperationalPumpPolicy p_;const unsigned mainsHz_;std::atomic<uint32_t> desired_{0},desiredRate_{0},heartbeat_{0};
    HmiSlot<PhysicalWizardStage> stages_;HmiSlot<PhysicalWizardStatus> status_;HmiSlot<PhysicalWizardReceipt> receipts_;
    uint32_t session_=0,lastBeat_=0;unsigned sessionRate_=0;uint64_t beatAt_=0,started_=0,lastTicket_=0;
    bool failed_=false,running_=false,finishing_=false;
    PhysicalWizardStage current_{};PhysicalWizardReceipt capture_{};CountSnapshot previous_{};
};
}
