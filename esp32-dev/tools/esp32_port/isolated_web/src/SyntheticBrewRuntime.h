#pragma once
// USB bench ONLY. Simulated line, temperature and pressure. Never physical IO.
#include "SyntheticWebInputs.h"
#include "../../target/RinseIntent.h"
#include "../../target/HmiBenchSession.h"
namespace gaggia::webbench {
class SyntheticBrewRuntime {
public:
    bool boot(MachineShadow& machine){
        if(ready_||!pump_.reset(0)||!timingFor(60,timing_))return false;
        for(unsigned i=0;i<33;++i){now_+=timing_.nominalUs;pump_.edge(now_,[](uint64_t){return true;});}
        edge_=now_+timing_.nominalUs;control_=now_;
        for(unsigned i=0;i<4000&&machine.view().mode!=MachineMode::Idle;++i){if(!tick(machine,false))return false;}
        ready_=machine.view().mode==MachineMode::Idle;return ready_;
    }
    bool setSwitch(bool on,const MachineShadow& m){
        if(!ready_||failed_)return false;
        if(on&&!raw_&&(m.view().mode!=MachineMode::Idle||((!selected_||m.temporaryConsumed())&&rinse_.state()!=RinseState::Prepared)))return false;
        raw_=on;return true;
    }
    void selected(){selected_=true;}
    bool arm(MachineShadow& m,AutoStopMode mode,uint32_t value){return editable(m)&&m.armAutomaticStop(mode,value,input());}
    // Shared by the actual isolated USB dispatcher and end-to-end test.
    // Save first; an unsuccessful save never changes the armed mode.
    template<class Prefs> BenchTouchReply touch(uint64_t wall,const BenchTouchInput& event,MachineShadow& machine,HmiBenchSession& h,HmiLocalCatalog& catalog,ProfileApi& api,Prefs& prefs,const MaintenanceStoragePermit& permit,int& armResult){
        armResult=-1;const auto field=h.field();const auto draft=h.draft();
        auto r=h.touch(wall,event.context,event.page,event.component,event.edge,editable(machine),catalog,api,prefs,permit);
        if(event.page==22&&r.result==BenchTouchResult::Saved){
            const auto mode=field==StopPreferenceEdit::Time?AutoStopMode::Time:field==StopPreferenceEdit::Volume?AutoStopMode::Volume:AutoStopMode::None;
            armResult=arm(machine,mode,mode==AutoStopMode::None?0:draft)?(mode==AutoStopMode::None?0:1):2;
        }else if(event.page==22&&r.result==BenchTouchResult::Closed)armResult=arm(machine,AutoStopMode::None,0)?0:2;
        return r;
    }
    bool editable(const MachineShadow& m)const{return ready_&&!failed_&&!raw_&&m.view().mode==MachineMode::Idle&&rinse_.state()==RinseState::Disarmed;}
    MachineInput input()const{MachineInput in{{93,now_,true},{3,now_,true},selection_,raw_,false};return in;}
    MachineInput serviceInput()const{auto in=input();in.inputFault=failed_||rinse_.state()!=RinseState::Disarmed;return in;}
    bool rinsePrepare(const MachineShadow& m,const TraceSummary& shot){return editable(m)&&context_!=UINT64_MAX&&rinse_.prepare(now_,++context_,shot,{true,false,false,Selection::None});}
    bool rinseHome(){return rinse_.home({!failed_,raw_,false,selection_});}
    RinseState rinseState()const{return rinse_.state();}
    bool failed()const{return failed_;}
    // One 5 ms synthetic control release per call. No catch-up after network
    // delays. Synthetic shot time is simulation time, not measured wall time.
    // Map only the publication timestamps onto the service monotonic clock.
    template<size_t N> bool step(uint64_t wall,MachineShadow& m,RecipeIdentity id,SharedTrace<N>& trace,LiveTelemetry& latest){
        if(!ready_||failed_||wall<=lastWall_)return false;
        if(!tick(m,true)){failed_=true;latest=capture_.captureMachine(now_,m,lastInput_,false,id.id,id.revision);latest.captured=wall;trace.consume(wall,latest);return false;}
        auto v=capture_.captureMachine(now_,m,lastInput_,true,id.id,id.revision);
        v.captured=wall;v.pressure.time=wall;v.temperature.time=wall;
        if(v.view.grant.allowed){auto& g=v.view.grant;const auto remain=g.expires>now_?g.expires-now_:0;g.issued=wall;g.expires=wall+remain;}
        if(v.source.flowStampUs){const auto age=now_-v.source.flowStampUs;v.source.flowStampUs=age<=wall?wall-age:0;}
        latest=v;lastWall_=wall;return trace.consume(wall,v);
    }
private:
    bool tick(MachineShadow& m,bool run){
        // Advance only simulated edges/acknowledgements up to next release.
        while(true){now_=std::min({edge_,alarm_,control_});
            if(now_==alarm_){pump_.expired(now_);alarm_=UINT64_MAX;}
            if(now_==edge_){pump_.edge(now_,[](uint64_t){return true;});if(pump_.stats().pending)alarm_=now_+timing_.gateUs;edge_+=timing_.nominalUs;}
            if(pump_.stats().fault!=ShadowFault::None)return false;
            if(now_!=control_)continue;
            selection_=switches_.sample(now_,raw_,false,false);
            auto in=input();in.temperature.value+=m.brewTemperatureOffset();
            // Rinse simulation intentionally has NO hydraulic demand. Suppress
            // brew input to the controller, so a rinse cannot create a shot.
            if(run&&rinse_.state()!=RinseState::Disarmed){
                rinse_.observe(now_,{true,raw_,false,selection_},rinse_.retainedShot());
                in.brew=false;in.selection=Selection::None;
            }
            lastInput_=in;ShadowTransaction tx(now_,pump_.stats());m.tick(now_,in,tx);
            control_+=5000;
            return tx.commit(now_,20000,pump_)&&m.view().mode!=MachineMode::Critical;
        }
    }
    ShadowPump pump_;LineTiming timing_{};LocalInputs switches_{10000};TelemetryCapture capture_;RinseIntent rinse_;
    MachineInput lastInput_{};Selection selection_=Selection::None;uint64_t now_=0,edge_=0,alarm_=UINT64_MAX,control_=0,lastWall_=0,context_=0;
    bool raw_=false,ready_=false,failed_=false,selected_=false;
};
}
