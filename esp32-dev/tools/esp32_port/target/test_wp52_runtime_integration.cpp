#include "MonitorApi.h"
#include "AdaptiveObservationInput.h"
#include "TaskLaunch.h"
#include "LiveDisplay.h"
#include <cassert>
#include <iostream>
#include <string>
using namespace gaggia::target;
static LiveTelemetry frame(uint64_t base,uint64_t shot,uint32_t ms){
    LiveTelemetry s{};s.committed=s.shotAvailable=s.shotRunning=true;s.view.mode=MachineMode::Brew;s.shot.valid=s.shot.output=true;s.shotId=shot;s.captured=base+uint64_t(ms)*1000;s.phase=ms>=1000?1:0;s.source={ms?s.captured:0,2,3,ms>=1000?ms-1000:ms,true,true};
    s.adaptiveFrame.plan={{0,3,100,500,.8f,3.5f,.5f,1.f},1000,2,9,9,12,12};
    s.adaptiveFrame.flow={};auto& f=s.adaptiveFrame.flow;f.phase=s.phase;f.elapsedMs=s.source.phaseElapsedMs;f.pressure=9;f.wholePhase=true;
    s.adaptiveFrame.previousPhaseMs=ms>=1000?1000:0;return s;
}
int main(){
    unsigned learned=0,rejected=0;
    for(unsigned transport=0;transport<2;++transport){
    for(unsigned i=0;i<1200;++i){
        const unsigned variant=i%12;const uint64_t b=1000000+uint64_t(i)*2000000;AdaptiveRuntimeObserver o(250000);AdaptiveQualification q{uint64_t(i)+1,2,3,4,true};
        auto consume=[&](uint64_t at,const LiveTelemetry* s,const AdaptiveQualification* qualification=nullptr,const QualifiedFlowEvidence* evidence=nullptr){
            if(!transport){o.consume(at,s,qualification,evidence);return;}
            AdaptiveObservationPublication p{};p.publishedAt=at;if(qualification)p.qualification=*qualification;if(evidence){p.hasEvidence=true;p.evidence=*evidence;}
            consumeAdaptivePublication(o,at,s,qualification?&p:nullptr,250000);
        };
        auto s=frame(b,q.shot,0);consume(b,&s,variant==1?nullptr:&q);
        for(unsigned ms=500;ms<=900;ms+=100){s=frame(b,q.shot,ms);QualifiedFlowEvidence e{q,s.source.flowStampUs,2.25f,true,true,true};
            if(ms==900){if(variant==2)e.stampUs--;if(variant==3)s.adaptiveFrame.flow.wholePhase=false;if(variant==4)s.adaptiveFrame.flow.held=true;if(variant==5)e.bypassExcluded=false;if(variant==6)e.calibratedDomain=false;if(variant==7)e.outputEstablished=false;if(variant==8)e.binding.calibrationRevision++;}
            consume(s.captured,&s,&q,&e);
        }
        auto last=s;s=frame(b,q.shot,1000);s.source.flowStampUs=last.source.flowStampUs;s.adaptiveFrame.flow=last.adaptiveFrame.flow;
        if(variant==9)s.adaptiveFrame.previousPhaseMs=950;
        if(variant==10)s.source.recipeRevision++;
        if(variant==11)s.phase=2;
        consume(s.captured,&s,&q);const auto r=o.report();
        if(!variant){assert(r.state==AdaptiveRuntimeState::LearnedPreview&&r.decision.learned&&r.decision.target==2.25f&&r.calibrationRevision==4);++learned;SharedTrace<4> trace;assert(trace.consume(s.captured,s,&r));AdaptiveRuntimeReport read{};assert(trace.adaptiveReport(read)&&read.shot==r.shot&&read.decision.target==r.decision.target);char buf[2048];assert(telemetryJson(s.captured,&s,buf,sizeof buf,&read));assert(std::string(buf).find("\"observed_target_ml_s\":2.250")!=std::string::npos);read.recipeRevision++;assert(telemetryJson(s.captured,&s,buf,sizeof buf,&read)&&std::string(buf).find("observed_target_ml_s")==std::string::npos);}
        else {assert(!r.decision.learned&&r.state!=AdaptiveRuntimeState::LearnedPreview);++rejected;}
        consume(s.captured+1,nullptr);assert(o.report().state==AdaptiveRuntimeState::Idle);consume(s.captured+2,&s,&q);assert(o.report().state==AdaptiveRuntimeState::Idle);
    }
    }
    for(unsigned variant=0;variant<5;++variant){AdaptiveRuntimeObserver observer(250000);auto s=frame(2000000,1,0);AdaptiveObservationPublication p{{1,2,3,4,true},{},s.captured,false};
        if(variant==0)p.publishedAt-=250001;
        else if(variant==1)++p.publishedAt;
        else if(variant==2)p.qualification.shot=2;
        else if(variant==3)p.qualification.calibrationRevision=0;
        else p.qualification.qualified=false;
        consumeAdaptivePublication(observer,s.captured,&s,&p,250000);assert(observer.report().state==AdaptiveRuntimeState::Unqualified);}
    // New shadow-only execution: same qualified report must bind to the
    // last committed shot, slew toward the learned target, then fail closed.
    {auto s=frame(1000000,1,1000);AdaptiveObservationPublication p{{1,2,3,4,true},{},s.captured,false};AdaptiveRuntimeReport report{1,2,3,4,AdaptiveRuntimeState::LearnedPreview,{3,9,true},s.captured};
        auto q=shadowAdaptiveInput(s.captured,s,&p,&report);assert(q.qualified&&q.target==3);
        ShadowAdaptiveTarget target;BrewCommand cmd{};cmd.target=2;cmd.restriction=9;
        assert(target.apply(s.adaptiveFrame.plan,1,0,1000,s.captured,&q,false,cmd)&&cmd.target==2);
        for(unsigned i=1;i<=10;++i){auto now=s.captured+uint64_t(i)*100000;q.observedAt=now;cmd.target=2;assert(target.apply(s.adaptiveFrame.plan,1,i*100,1000,now,&q,false,cmd));assert(std::fabs(cmd.target-(2.f+i*.1f))<.001f&&cmd.restriction==9);}
        cmd.target=2;assert(!target.apply(s.adaptiveFrame.plan,1,1100,1000,q.observedAt+1,&q,true,cmd)&&cmd.target==2);assert(!target.apply(s.adaptiveFrame.plan,1,1101,1000,q.observedAt+2,&q,false,cmd));
        target.reset();assert(!target.apply(s.adaptiveFrame.plan,1,251,1000,q.observedAt,&q,false,cmd));
        for(unsigned i=0;i<6;++i){auto a=p;auto b=report;auto t=s;if(i==0)a.qualification.shot++;if(i==1)b.recipeRevision++;if(i==2)b.calibrationRevision++;if(i==3)b.snapshotUs++;if(i==4)t.view.pressureHeld=true;if(i==5)a.publishedAt-=250001;assert(!shadowAdaptiveInput(s.captured,t,&a,&b).qualified);}
        std::cout<<"Qualified shadow adaptive execution: slew, unchanged pressure restriction, stale/mismatched reports and latched fallback passed.\n";
    }
    TaskHealth health;TaskLaunch launch;assert(launch.begin());health.initialized(RuntimeRole::Pressure,true);health.initialized(RuntimeRole::Temperature,false);health.initialized(RuntimeRole::Controller,true);health.exited(RuntimeRole::Temperature);assert(launch.finish(true));auto h=health.snapshot();assert(h.initialized==5&&h.failed==2&&h.exited==2);
    auto s=frame(1000000,1,0);s.view.mode=MachineMode::HotWater;auto b=liveBatch(s.captured,s,0);std::string wire(reinterpret_cast<const char*>(b.bytes.data()),b.size);assert(wire.find("targetState=1")!=std::string::npos);
    s.view.mode=MachineMode::Idle;b=liveBatch(s.captured,s,0);wire.assign(reinterpret_cast<const char*>(b.bytes.data()),b.size);assert(wire.find("targetState=0")!=std::string::npos);
    std::cout<<learned<<" qualified advisory captures (direct and mailbox publication); "<<rejected<<" invalid/unqualified runtime cases rejected; stale rearm, report matching, startup health and Nextion target mode passed.\n";
    std::cout<<"Host object bytes: MachineShadow="<<sizeof(MachineShadow)<<", LiveTelemetry="<<sizeof(LiveTelemetry)<<", observer="<<sizeof(AdaptiveRuntimeObserver)<<"\n";
}
