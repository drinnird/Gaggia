#pragma once
// WP44: inert, single-controller-owner maintenance sequence. Shadow demand
// is NOT an actuator grant. No machine hooks, GPIO, heap, locks or storage.
// A future qualified adapter must supply fresh trusted local confirmations,
// independent guards and actual event-aligned counts; no HTTP caller may do so.
#include "PumpWizardEvidence.h"
namespace gaggia::target::wizard {
enum class Mode:uint8_t {Quick,Comprehensive,VerifyExisting,GuidedVolume,QuickVolume,VerifyVolume};
enum class StageKind:uint8_t {Prime,Training,Verification};
enum class SequenceState:uint8_t {Idle,AwaitReady,Running,Settling,AwaitFit,AwaitPrediction,AwaitMeasurement,AwaitReview,PreviewDone,Cancelled,Failed};
enum class Failure:uint8_t {None,Guard,Clock,Count,Deadline,Schedule,Service,Disconnect,Cancelled};
struct StageLimits {unsigned demand=0;uint64_t targetClicks=0,hardClicks=0,maxUs=0;};
struct SequencePlan {
    Mode mode{};StageLimits prime{},training{};
    std::array<unsigned,MaxKnots> demands{};
    std::array<Plan,Holdouts> holdouts{};
    uint64_t settleUs=0,waitUs=0,maxSessionUs=0,verificationHardClicks=0;
    unsigned edgeRate=0;uint32_t baselineRevision=0,existingRevision=0;
    // Three reviewed counted-volume stages, reused at each demand level.
    std::array<StageLimits,3> volumeTraining{};
    std::array<double,3> expectedMl{};
    bool guided()const{return mode==Mode::GuidedVolume;}
    bool quickVolume()const{return mode==Mode::QuickVolume;}
    bool verifyVolume()const{return mode==Mode::VerifyVolume;}
    bool standalone()const{return mode==Mode::VerifyExisting||verifyVolume();}
    bool countedVolume()const{return guided()||quickVolume()||verifyVolume();}
    size_t verificationCount()const{return quickVolume()||verifyVolume()?1:Holdouts;}
    size_t knots()const{return (mode==Mode::Quick||guided())?3:mode==Mode::Comprehensive?5:0;}
    size_t trainingCount()const{return quickVolume()?1:(guided()?3:2)*knots();}
    size_t stages()const{return 1+trainingCount()+verificationCount();}
    bool valid(const Policy& p)const{
        if(mode!=Mode::Quick&&mode!=Mode::Comprehensive&&mode!=Mode::VerifyExisting&&!countedVolume())return false;
        if(!baselineRevision||(standalone()&&!existingRevision)||!settleUs||!waitUs||!maxSessionUs||settleUs>=maxSessionUs||waitUs>maxSessionUs||
           (edgeRate!=50&&edgeRate!=60&&edgeRate!=100&&edgeRate!=120)||!verificationHardClicks||verificationHardClicks>p.maxClicks)return false;
        auto limits=[&](const StageLimits& l){return l.demand>0&&l.demand<=100&&l.targetClicks&&l.hardClicks>=l.targetClicks&&l.hardClicks<=p.maxClicks&&l.maxUs&&l.maxUs<=p.maxRunUs&&l.maxUs<maxSessionUs;};
        if(!limits(prime)||(knots()&&!guided()&&(!limits(training)||training.targetClicks<p.minClicks)))return false;
        if(guided())for(size_t i=0;i<3;++i){const auto& l=volumeTraining[i];if(!limits(l)||l.targetClicks<p.minClicks||!positive(expectedMl[i])||expectedMl[i]<p.minMl||expectedMl[i]>p.maxMl||(i&&(l.targetClicks<=volumeTraining[i-1].targetClicks||expectedMl[i]<=expectedMl[i-1])))return false;}
        if(quickVolume()&&(!limits(training)||training.targetClicks<p.minClicks||!demands[0]||demands[0]>100||!positive(expectedMl[0])||expectedMl[0]<p.minMl||expectedMl[0]>p.maxMl))return false;
        for(size_t i=0;i<knots();++i)if(!demands[i]||demands[i]>100||(i&&demands[i]<=demands[i-1]))return false;
        for(size_t i=0;i<verificationCount();++i){uint64_t duration=0;if(!holdouts[i].valid(p,duration)||duration>=maxSessionUs||verificationHardClicks<p.minClicks||holdouts[i].volume()!=countedVolume())return false;
            if(guided()&&(holdouts[i].knot!=i||holdouts[i].demand!=demands[i]||holdouts[i].hardClicks>verificationHardClicks))return false;
            if((quickVolume()||verifyVolume())&&(holdouts[i].demand!=demands[0]||holdouts[i].hardClicks>verificationHardClicks))return false;
            for(size_t j=0;j<i;++j){
                if(holdouts[i].id==holdouts[j].id)return false;
                bool identical=!guided()&&holdouts[i].count==holdouts[j].count;
                if(identical)for(size_t k=0;k<holdouts[i].count;++k)if(holdouts[i].segments[k].demand!=holdouts[j].segments[k].demand||holdouts[i].segments[k].durationUs!=holdouts[j].segments[k].durationUs){identical=false;break;}
                if(identical)return false;
            }}
        return true;
    }
    // Guided volumes group all three volumes at each rate. Legacy modes
    // retain their original sweep/repeat order.
    size_t knot(size_t index)const{const size_t n=knots();return quickVolume()?0:guided()?index/volumeTraining.size():index<n?index:n?(index-n+1)%n:0;}
};
// Construct nominal 20/40/60 mL counts from the existing factory model.
// The caller supplies reviewed time/count/pressure/demand limits; this does
// not make any defaults or measured electrical path qualified for operation.
inline bool configureGuidedVolumes(SequencePlan& plan,const PumpCalibration& baseline,const Policy& policy,float referencePressure){
    if(!plan.guided()||!policy.valid(baseline)||!finite(referencePressure)||referencePressure<policy.lowPressure||referencePressure>policy.highPressure)return false;
    const auto per=PumpRegulation(baseline).perClick(referencePressure);if(!per.valid)return false;
    auto next=plan;
    for(size_t i=0;i<3;++i){
        next.expectedMl[i]=20.*(i+1);
        auto& l=next.volumeTraining[i];const double clicks=std::round(next.expectedMl[i]/per.value);
        if(!positive(clicks)||clicks<double(policy.minClicks)||clicks>double(l.hardClicks)||clicks>=double(UINT64_MAX))return false;
        l.targetClicks=uint64_t(clicks);
        auto& h=next.holdouts[i];h.targetMl=30;h.referencePressure=referencePressure;h.demand=next.demands[i];h.knot=i;
    }
    if(!next.valid(policy))return false;
    plan=next;return true;
}
// Locally reviewed medium-flow demand/rate, pressure and limits. Count the
// nominal training volume using the currently saved curve, not factory if
// calibrated. The measured run, not this nominal prediction, drives the fit.
inline bool configureQuickVolume(SequencePlan& plan,const PumpCalibration& baseline,const Model* prior,const Policy& policy,float referencePressure){
    if(!plan.quickVolume()||!policy.valid(baseline)||!finite(referencePressure)||referencePressure<policy.lowPressure||referencePressure>policy.highPressure)return false;
    auto next=plan;auto& h=next.holdouts[0];h.targetMl=30;h.referencePressure=referencePressure;h.demand=next.demands[0];
    double factor=1;h.knot=prior?prior->count/2:1;
    if(prior&&(!prior->valid(policy)||prior->baselineRevision!=next.baselineRevision||prior->edgeRate!=next.edgeRate||prior->baseline.mainsHz!=baseline.mainsHz||prior->baseline.zeroFlowPerClick!=baseline.zeroFlowPerClick||prior->baseline.minPressure!=baseline.minPressure||prior->baseline.maxPressure!=baseline.maxPressure||prior->revision!=next.existingRevision||!prior->correction(prior->knots[h.knot].rate,std::clamp(double(referencePressure),prior->lowPressure,prior->highPressure),factor)))return false;
    if(!prior&&next.existingRevision&&next.existingRevision!=next.baselineRevision)return false;
    const auto per=PumpRegulation(baseline).perClick(prior?float(std::clamp(double(referencePressure),prior->lowPressure,prior->highPressure)):referencePressure);if(!per.valid)return false;
    next.expectedMl[0]=60;const double clicks=std::round(60/(double(per.value)*factor));
    if(!positive(clicks)||clicks<double(policy.minClicks)||clicks>double(next.training.hardClicks)||clicks>=double(UINT64_MAX))return false;
    next.training.targetClicks=uint64_t(clicks);if(!next.valid(policy))return false;plan=next;return true;
}
inline bool configureVerifyVolume(SequencePlan& plan,const PumpCalibration& baseline,const Model* prior,const Policy& policy,float referencePressure){
    if(!plan.verifyVolume()||!policy.valid(baseline)||!finite(referencePressure)||referencePressure<policy.lowPressure||referencePressure>policy.highPressure)return false;
    auto next=plan;auto& h=next.holdouts[0];h.targetMl=30;h.referencePressure=referencePressure;h.demand=next.demands[0];h.knot=prior?prior->count/2:0;
    if(prior&&(!prior->valid(policy)||prior->revision!=next.existingRevision||prior->baselineRevision!=next.baselineRevision||prior->edgeRate!=next.edgeRate))return false;
    if(!next.valid(policy))return false;
    plan=next;return true;
}
struct LocalGuards {
    bool localMaintenance=false,switchesReleased=false,exclusiveOwner=false,heaterInhibited=false,
         sensorsFresh=false,pressureSafe=false,temperatureSafe=false,lineQualified=false,
         reservoirReady=false,outletReady=false,interfaceAvailable=false;
    bool safe()const{return localMaintenance&&switchesReleased&&exclusiveOwner&&heaterInhibited&&sensorsFresh&&pressureSafe&&temperatureSafe&&lineQualified&&reservoirReady&&outletReady;}
};
struct StageRecord {
    uint64_t session=0,ticket=0,planId=0,begin=0,end=0,clicks=0;uint32_t revision=0;
    StageKind kind{};size_t knot=0;unsigned edgeRate=0;bool complete=false;uint64_t initialTotal=0;bool volumeTarget=false;
};
struct SequenceSnapshot {
    SequenceState state{};Failure failure{};uint64_t session=0,ticket=0;size_t index=0,total=0;
    StageKind kind{};size_t knot=0;unsigned shadowDemand=0;uint32_t revision=0;StageRecord record{};double expectedMl=0;uint64_t targetClicks=0;bool quickVolume=false;
};
// Single owner invokes these methods; localReady is a trusted physical event,
// not a request field. Receipt methods accept ONLY service-produced verdicts.
class PumpWizardSequence {
public:
    SequenceSnapshot snapshot()const{return {state_,failure_,session_,ticket_,index_,session_?plan_.stages():0,kind(),knot(),demand_,revision_,record_,expectedVolume(),targetCount(),(plan_.quickVolume()||plan_.verifyVolume())};}
    bool begin(const SequencePlan& plan,const Policy& p,const PumpCalibration& baseline,uint64_t session,uint64_t now,const LocalGuards& g){
        if(active()||!session||session<=session_||now<lastNow_||!g.safe()||!g.interfaceAvailable||!p.valid(baseline)||!plan.valid(p)||
          (plan.edgeRate!=baseline.mainsHz&&plan.edgeRate!=2*baseline.mainsHz)||ticket_>UINT64_MAX-plan.stages())return false;
        plan_=plan;minVerifyClicks_=p.minClicks;session_=session;started_=lastNow_=since_=now;index_=0;revision_=plan.standalone()?plan.existingRevision:0;
        failure_=Failure::None;record_={};initial_={};previous_={};demand_=0;preparedClicks_=0;state_=SequenceState::AwaitReady;++ticket_;return true;
    }
    // Called by the trusted controller/service handoff only, pump off. The
    // count was calculated from the immutable candidate before local readiness.
    bool prepareVolume(uint64_t session,uint64_t ticket,uint32_t revision,uint64_t clicks){
        if(state_!=SequenceState::AwaitReady||!matches(session,ticket)||kind()!=StageKind::Verification||!verification().volume()||revision!=revision_||clicks<minVerifyClicks_||clicks>verification().hardClicks)return false;
        if(preparedClicks_&&preparedClicks_!=clicks)return false;
        preparedClicks_=clicks;return true;
    }
    bool authorize(uint64_t session,uint64_t ticket,bool localReady,uint64_t now,const CountSnapshot& count,const LocalGuards& g){
        if(state_!=SequenceState::AwaitReady||!matches(session,ticket)||!localReady)return false;
        if(!advanceClock(now,g))return false;
        if(kind()==StageKind::Verification&&verification().volume()&&!preparedClicks_)return false;
        if(!count.valid||count.timeUs!=now||count.edgeRate!=plan_.edgeRate||(previous_.valid&&count.total!=previous_.total))return fail(Failure::Count);
        initial_=previous_=count;since_=now;segment_=0;segmentStart_=now;record_={};state_=SequenceState::Running;
        demand_=kind()==StageKind::Prime?plan_.prime.demand:kind()==StageKind::Training?plan_.demands[knot()]:verification().volume()?verification().demand:verification().segments[0].demand;
        return true;
    }
    // No service calls or floating-point work in tick. Snapshot counts must
    // be captured at this release in the shadow harness. Missing boundaries
    // invalidate evidence, not cause a catch-up pump burst.
    bool tick(uint64_t now,const CountSnapshot& count,const LocalGuards& g){
        if(!active()||!advanceClock(now,g))return false;
        if(state_==SequenceState::Settling){
            if(!count.valid||count.timeUs!=now||count.edgeRate!=plan_.edgeRate||count.total!=previous_.total)return fail(Failure::Count);
            if(now-since_>=plan_.settleUs){
                if(kind()==StageKind::Prime)next(now);
                else{since_=now;state_=kind()==StageKind::Verification?SequenceState::AwaitPrediction:SequenceState::AwaitMeasurement;}
            }return true;
        }
        if(state_!=SequenceState::Running){if(previous_.valid&&(!count.valid||count.timeUs!=now||count.edgeRate!=plan_.edgeRate||count.total!=previous_.total))return fail(Failure::Count);return true;}
        if(!count.valid||count.timeUs!=now||count.edgeRate!=plan_.edgeRate||count.total<previous_.total||count.timeUs<=previous_.timeUs)return fail(Failure::Count);
        const uint64_t dt=count.timeUs-previous_.timeUs,delta=count.total-previous_.total;
        // A conservative upper bound of one command per observed line edge,
        // with one boundary event of slack. Avoid overflowing arithmetic.
        const uint64_t whole=dt/1000000,rem=dt%1000000;
        if(whole>UINT64_MAX/plan_.edgeRate)return fail(Failure::Count);
        const uint64_t maxWhole=whole*plan_.edgeRate,extra=(rem*plan_.edgeRate)/1000000+1;
        if(maxWhole>UINT64_MAX-extra||delta>maxWhole+extra)return fail(Failure::Count);
        const uint64_t clicks=count.total-initial_.total;
        if(kind()!=StageKind::Verification||verification().volume()){
            const auto l=kind()==StageKind::Prime?plan_.prime:kind()==StageKind::Training?trainingLimits():StageLimits{verification().demand,preparedClicks_,verification().hardClicks,verification().maxUs};
            if(clicks>l.hardClicks)return fail(Failure::Count);
            if(now-initial_.timeUs>l.maxUs)return fail(Failure::Deadline);
            if(clicks>=l.targetClicks){previous_=count;finish(now,clicks);return true;}
            if(now-initial_.timeUs>=l.maxUs)return fail(Failure::Deadline);
        }else{
            if(clicks>plan_.verificationHardClicks||(!demand_&&count.total!=previous_.total))return fail(Failure::Count);
            const auto s=verification().segments[segment_];const auto elapsed=now-segmentStart_;
            if(elapsed>s.durationUs)return fail(Failure::Schedule);
            if(elapsed==s.durationUs){
                ++segment_;segmentStart_=now;
                if(segment_==verification().count){if(clicks<minVerifyClicks_)return fail(Failure::Count);previous_=count;finish(now,clicks);return true;}
                demand_=verification().segments[segment_].demand;
            }
        }
        previous_=count;return true;
    }
    // Copy the planned verification schedule while pump-off, before local
    // authorization; service can freeze the model/plan using the existing
    // WP43 Verification transaction. No pointer into mutable controller state.
    bool plannedVerification(uint64_t session,uint64_t ticket,Plan& out)const{
        out={};if(state_!=SequenceState::AwaitReady||!matches(session,ticket)||kind()!=StageKind::Verification)return false;
        out=verification();return true;
    }
    bool fitReceipt(uint64_t session,uint64_t ticket,uint32_t candidateRevision,bool accepted,uint64_t now,const LocalGuards& g){
        if(state_!=SequenceState::AwaitFit||!matches(session,ticket))return false;
        if(!advanceClock(now,g))return false;
        if(!accepted||!candidateRevision||candidateRevision==plan_.baselineRevision)return fail(Failure::Service);
        revision_=candidateRevision;next(now);return true;
    }
    bool predictionReceipt(uint64_t session,uint64_t ticket,uint64_t planId,uint32_t revision,bool frozen,uint64_t now,const LocalGuards& g){
        if(state_!=SequenceState::AwaitPrediction||!matches(session,ticket)||planId!=record_.planId||revision!=record_.revision)return false;
        if(!advanceClock(now,g))return false;
        if(!frozen)return fail(Failure::Service);
        frozenAt_=now;since_=now;state_=SequenceState::AwaitMeasurement;return true;
    }
    bool measurementReceipt(uint64_t session,uint64_t ticket,bool accepted,uint64_t now,const LocalGuards& g){
        if(state_!=SequenceState::AwaitMeasurement||!matches(session,ticket))return false;
        if(!advanceClock(now,g))return false;
        if(kind()==StageKind::Verification&&now<=frozenAt_)return false;
        if(!accepted)return fail(Failure::Service);
        if(kind()==StageKind::Training&&index_==plan_.trainingCount()){since_=now;state_=SequenceState::AwaitFit;return true;}
        if(index_+1==plan_.stages()){since_=now;state_=SequenceState::AwaitReview;return true;}
        next(now);return true;
    }
    // Final review only. No save/apply/commit API exists in this class.
    bool reviewReceipt(uint64_t session,uint64_t ticket,bool accepted,uint64_t now,const LocalGuards& g){
        if(state_!=SequenceState::AwaitReview||!matches(session,ticket))return false;
        if(!advanceClock(now,g))return false;
        if(!accepted)return fail(Failure::Service);
        demand_=0;state_=SequenceState::PreviewDone;return true;
    }
    void cancel(){if(active()){demand_=0;failure_=Failure::Cancelled;state_=SequenceState::Cancelled;record_.complete=false;}}
private:
    bool active()const{return state_!=SequenceState::Idle&&state_!=SequenceState::PreviewDone&&state_!=SequenceState::Failed&&state_!=SequenceState::Cancelled;}
    bool matches(uint64_t s,uint64_t t)const{return s==session_&&t==ticket_;}
    StageKind kind()const{return index_==0?StageKind::Prime:index_<=plan_.trainingCount()?StageKind::Training:StageKind::Verification;}
    size_t knot()const{return kind()==StageKind::Training?plan_.knot(index_-1):kind()==StageKind::Verification&&plan_.guided()?verification().knot:0;}
    StageLimits trainingLimits()const{return plan_.guided()?plan_.volumeTraining[(index_-1)%plan_.volumeTraining.size()]:plan_.training;}
    double expectedVolume()const{return !session_?0:kind()==StageKind::Training&&plan_.quickVolume()?plan_.expectedMl[0]:kind()==StageKind::Training&&plan_.guided()?plan_.expectedMl[(index_-1)%plan_.volumeTraining.size()]:kind()==StageKind::Verification?verification().targetMl:0;}
    uint64_t targetCount()const{return !session_?0:kind()==StageKind::Prime?plan_.prime.targetClicks:kind()==StageKind::Training?trainingLimits().targetClicks:preparedClicks_;}
    const Plan& verification()const{return plan_.holdouts[index_-1-plan_.trainingCount()];}
    bool fail(Failure why){demand_=0;failure_=why;state_=SequenceState::Failed;record_.complete=false;return false;}
    bool advanceClock(uint64_t now,const LocalGuards& g){
        if(now<lastNow_)return fail(Failure::Clock);
        lastNow_=now;if(!g.safe())return fail(Failure::Guard);
        // Conservative choice: disconnect terminates the candidate, even midstage.
        if(!g.interfaceAvailable)return fail(Failure::Disconnect);
        if(now-started_>=plan_.maxSessionUs||(state_!=SequenceState::Running&&state_!=SequenceState::Settling&&now-since_>=plan_.waitUs))return fail(Failure::Deadline);
        return true;
    }
    void next(uint64_t now){demand_=0;preparedClicks_=0;++index_;++ticket_;record_={};since_=now;state_=SequenceState::AwaitReady;}
    void finish(uint64_t now,uint64_t clicks){
        demand_=0;record_={session_,ticket_,kind()==StageKind::Verification?verification().id:0,initial_.timeUs,now,clicks,kind()==StageKind::Verification?revision_:plan_.baselineRevision,kind(),knot(),plan_.edgeRate,true,initial_.total,kind()==StageKind::Verification&&verification().volume()};
        since_=now;state_=SequenceState::Settling;
    }
    SequencePlan plan_{};SequenceState state_=SequenceState::Idle;Failure failure_=Failure::None;
    uint64_t session_=0,ticket_=0,started_=0,lastNow_=0,since_=0,segmentStart_=0,frozenAt_=0;
    uint64_t minVerifyClicks_=0,preparedClicks_=0;size_t index_=0,segment_=0;uint32_t revision_=0;unsigned demand_=0;
    CountSnapshot initial_{},previous_{};StageRecord record_{};
};
// Service-side provenance join before WP43 fit/replay. The caller must own
// immutable captured windows and the actual trusted controller record. Never
// treat data received from a browser as that record or as measured line events.
inline bool stageMatchesRun(const StageRecord& r,const Run& run){
    if(!r.complete||!r.session||!r.ticket||!r.revision||r.kind==StageKind::Prime||r.end<=r.begin||!r.clicks||
        run.id!=r.ticket||run.planId!=r.planId||!run.initial.valid||run.initial.timeUs!=r.begin||run.initial.total!=r.initialTotal||run.initial.edgeRate!=r.edgeRate||
        !run.windows||!run.count||run.count>MaxDeliveryWindows||!run.complete||!run.unrestricted||!run.heaterInhibited||!run.matchedCapture)return false;
    if((r.kind==StageKind::Training&&(r.planId||run.pattern!=Pattern::Regular))||
       (r.kind==StageKind::Verification&&(!r.planId||run.pattern!=(r.volumeTarget?Pattern::Regular:Pattern::Variable)))||
       (r.kind!=StageKind::Training&&r.kind!=StageKind::Verification))return false;
    const auto end=run.windows[run.count-1].count;
    return end.valid&&end.edgeRate==r.edgeRate&&end.timeUs==r.end&&end.total>=r.initialTotal&&end.total-r.initialTotal==r.clicks;
}
inline bool fitCompletedStages(const StageRecord* records,const Training* training,size_t count,size_t knots,const PumpCalibration& baseline,
    uint32_t baseRevision,uint32_t revision,const Policy& policy,const DeliveryPermit& permit,Fit& out){
    out={};if(!records||!training||(knots!=3&&knots!=5)||(count!=2*knots&&!(knots==3&&count==9)))return false;
    for(size_t i=0;i<count;++i)if(records[i].session!=records[0].session||records[i].kind!=StageKind::Training||records[i].revision!=baseRevision||records[i].knot!=training[i].knot||!stageMatchesRun(records[i],training[i].run))return false;
    return fit(training,count,knots,baseline,baseRevision,revision,policy,permit,out);
}
// Verification transaction must already have copied its model and plan
// before local authorization. The completed record binds replay to the
// actual captured interval. Frozen data remain owned by the service.
inline bool freezeCompletedStage(const StageRecord& record,const Run& run,Verification& verification,uint64_t now,const DeliveryPermit& permit){
    if(record.kind!=StageKind::Verification||!stageMatchesRun(record,run)||!verification.freeze(run,now,permit))return false;
    const auto q=verification.prediction();
    if(q.runId!=record.ticket||q.planId!=record.planId||q.revision!=record.revision||q.summary.begin!=record.begin||q.summary.end!=record.end||q.summary.clicks!=record.clicks){verification.cancel();return false;}
    return true;
}
inline bool measureCompletedVerification(const SequenceSnapshot& snapshot,Verification& verification,const Measurement& measurement,uint64_t now,const DeliveryPermit& permit){
    const auto& r=snapshot.record;const auto p=verification.prediction();
    if(snapshot.state!=SequenceState::AwaitMeasurement||!r.complete||r.kind!=StageKind::Verification||snapshot.session!=r.session||snapshot.ticket!=r.ticket||snapshot.revision!=r.revision||
       p.runId!=r.ticket||p.planId!=r.planId||p.revision!=r.revision||p.summary.begin!=r.begin||p.summary.end!=r.end||p.summary.clicks!=r.clicks)return false;
    return verification.measure(r.ticket,r.planId,measurement,now,permit);
}
// Service-only manual measurement validation; receipt is bound to completed
// record and must follow settling/prediction. Never an actuator authorization.
inline bool normalizeStageMeasurement(const SequenceSnapshot& s,uint64_t session,uint64_t ticket,const Measurement& m,const Policy& p,Normalized& result){
    result={};return s.state==SequenceState::AwaitMeasurement&&s.record.complete&&s.record.kind!=StageKind::Prime&&s.session==session&&s.ticket==ticket&&s.record.session==session&&s.record.ticket==ticket&&normalize(m,p,result);
}
}
