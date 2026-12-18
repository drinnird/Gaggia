#include "PumpWizardSequence.h"
#include <cassert>
#include <iostream>
using namespace gaggia::target;
using namespace gaggia::target::wizard;
const Policy policy{20,5000,30000000,1000000,20000,-.1,.8,1,2000,.01,.7,1.3,2,0,.02,.02,.05};
const LocalGuards safe{true,true,true,true,true,true,true,true,true,true,true};
static SequencePlan make(Mode mode,unsigned edge){
    SequencePlan p{};p.mode=mode;p.prime={25,10,12,2000000};p.training={50,30,32,5000000};p.demands={20,40,60,80,100};p.edgeRate=edge;p.baselineRevision=1;p.existingRevision=2;p.settleUs=200000;p.waitUs=10000000;p.maxSessionUs=300000000;p.verificationHardClicks=200;
    for(size_t i=0;i<Holdouts;++i){auto& h=p.holdouts[i];h.id=100+i;h.count=4;h.segments[0]={20+unsigned(i)*5,1000000};h.segments[1]={0,1000000};h.segments[2]={40,1000000};h.segments[3]={60,1000000};}return p;
}
static PumpCalibration base(unsigned edge){return {edge>60?edge/2:edge,.27f,-.2f,12.f};}
static Measurement measurement(){return {Unit::Grams,TemperatureSource::MeasuredCollection,30,10,.01,20,.1,.001,true,true,true};}
struct Harness {
    PumpWizardSequence seq;SequencePlan plan;uint64_t now=1000,total=0,session=1;unsigned edge;LocalGuards g=safe;
    Harness(Mode mode,unsigned e):plan(make(mode,e)),edge(e){assert(seq.begin(plan,policy,base(edge),session,now,g));}
    CountSnapshot count()const{return {now,total,true,edge};}
    SequenceSnapshot s()const{return seq.snapshot();}
    void off()const{assert(s().shadowDemand==0);}
    bool tick(uint64_t dt,uint64_t clicks=0){now+=dt;total+=clicks;return seq.tick(now,count(),g);}
    void authorize(){const auto t=s().ticket;assert(!seq.authorize(session,t,false,now,count(),g));assert(!seq.authorize(session,t+1,true,now,count(),g));off();assert(seq.authorize(session,t,true,now,count(),g));assert(!seq.authorize(session,t,true,now,count(),g));}
    void settle(){off();assert(tick(plan.settleUs-1));assert(s().state==SequenceState::Settling);assert(tick(1));off();}
    void run(){authorize();if(s().kind==StageKind::Verification){for(size_t i=0;i<4;++i){assert(s().shadowDemand==plan.holdouts[s().index-1-plan.trainingCount()].segments[i].demand);assert(tick(1000000,i==1?0:10));}}
        else{assert(tick(1000000,s().kind==StageKind::Prime?10:30));}assert(s().state==SequenceState::Settling&&s().record.complete);settle();}
    void acceptMeasurement(){auto snap=s();Normalized n{};assert(normalizeStageMeasurement(snap,session,snap.ticket,measurement(),policy,n));assert(n.ml>20);assert(!normalizeStageMeasurement(snap,session,snap.ticket+1,measurement(),policy,n));assert(!seq.measurementReceipt(session,snap.ticket+1,true,now,g));assert(seq.measurementReceipt(session,snap.ticket,true,++now,g));assert(!seq.measurementReceipt(session,snap.ticket,true,now,g));off();}
};
static void complete(){unsigned stages=0,training=0,verification=0;
    for(unsigned i=0;i<1000;++i){const unsigned edges[]{50,60,100,120};const Mode modes[]{Mode::Quick,Mode::Comprehensive,Mode::VerifyExisting};Harness h(modes[i%3],edges[i%4]);auto copy=h.plan;h.plan.demands[0]=99; // prove sequence owns plan copy
        assert(h.s().state==SequenceState::AwaitReady);h.off();h.plan=copy;h.run();++stages;
        for(size_t j=0;j<h.plan.trainingCount();++j){assert(h.s().kind==StageKind::Training&&h.s().knot==h.plan.knot(j));h.run();++stages;++training;assert(h.s().state==SequenceState::AwaitMeasurement);h.acceptMeasurement();}
        if(h.plan.trainingCount()){assert(h.s().state==SequenceState::AwaitFit);const auto s=h.s();assert(!h.seq.fitReceipt(h.session,s.ticket+1,2,true,h.now,h.g));assert(h.seq.fitReceipt(h.session,s.ticket,2,true,++h.now,h.g));h.off();}
        for(size_t j=0;j<Holdouts;++j){Plan frozen{};assert(h.seq.plannedVerification(h.session,h.s().ticket,frozen)&&frozen.id==100+j);assert(h.s().kind==StageKind::Verification&&h.s().revision==2);h.run();++stages;++verification;const auto s=h.s();assert(s.state==SequenceState::AwaitPrediction&&s.record.planId==100+j);Normalized n{};assert(!normalizeStageMeasurement(s,h.session,s.ticket,measurement(),policy,n));assert(!h.seq.measurementReceipt(h.session,s.ticket,true,h.now,h.g));assert(!h.seq.predictionReceipt(h.session,s.ticket,s.record.planId+1,2,true,h.now,h.g));assert(!h.seq.predictionReceipt(h.session,s.ticket,s.record.planId,3,true,h.now,h.g));assert(h.seq.predictionReceipt(h.session,s.ticket,s.record.planId,2,true,++h.now,h.g));assert(!h.seq.measurementReceipt(h.session,s.ticket,true,h.now,h.g));h.acceptMeasurement();}
        auto s=h.s();assert(s.state==SequenceState::AwaitReview);assert(h.seq.reviewReceipt(h.session,s.ticket,true,++h.now,h.g));assert(h.s().state==SequenceState::PreviewDone);h.off();assert(!h.seq.begin(h.plan,policy,base(h.edge),h.session,h.now,h.g));}
    std::cout<<"1000 Quick/Comprehensive/Verify Existing shadow sessions, "<<stages<<" locally authorized stages, "<<training<<" training runs, "<<verification<<" frozen-prediction stages across all four edge rates; stale/duplicate receipts and remote readiness denied.\n";
}
static void rejection(){unsigned guards=0;
    for(unsigned mask=0;mask<2047;++mask){LocalGuards g{bool(mask&1),bool(mask&2),bool(mask&4),bool(mask&8),bool(mask&16),bool(mask&32),bool(mask&64),bool(mask&128),bool(mask&256),bool(mask&512),bool(mask&1024)};PumpWizardSequence s;assert(!s.begin(make(Mode::Quick,100),policy,base(100),1,1,g));assert(s.snapshot().shadowDemand==0);++guards;}
    for(unsigned i=0;i<11;++i){Harness h(Mode::Quick,100);h.authorize();switch(i){case 0:h.g.localMaintenance=false;break;case 1:h.g.switchesReleased=false;break;case 2:h.g.exclusiveOwner=false;break;case 3:h.g.heaterInhibited=false;break;case 4:h.g.sensorsFresh=false;break;case 5:h.g.pressureSafe=false;break;case 6:h.g.temperatureSafe=false;break;case 7:h.g.lineQualified=false;break;case 8:h.g.reservoirReady=false;break;case 9:h.g.outletReady=false;break;case 10:h.g.interfaceAvailable=false;break;}assert(!h.tick(1000));assert(h.s().state==SequenceState::Failed);h.off();assert(!h.seq.authorize(h.session,h.s().ticket,true,h.now,h.count(),safe));}
    for(unsigned i=0;i<9;++i){Harness h(Mode::Quick,100);h.total=100;h.authorize();auto c=h.count();c.timeUs+=1000000;c.total+=1;uint64_t t=c.timeUs;switch(i){case 0:c.valid=false;break;case 1:c.edgeRate=120;break;case 2:c.total=0;break;case 3:c.timeUs--;break;case 4:c.total+=1000;break;case 5:c.total+=12;break;case 6:t=h.now-1;break;case 7:c.timeUs=t=h.now+h.plan.prime.maxUs;break;case 8:c.timeUs=t=h.now;break;}assert(!h.seq.tick(t,c,safe));assert(h.s().state==SequenceState::Failed);h.off();}
    {Harness h(Mode::Quick,100);h.authorize();h.seq.cancel();h.off();assert(h.s().state==SequenceState::Cancelled&&!h.tick(1000));assert(h.seq.begin(h.plan,policy,base(h.edge),2,h.now,safe));assert(!h.seq.authorize(1,h.s().ticket,true,h.now,h.count(),safe));}
    {Harness h(Mode::Quick,100);assert(!h.tick(h.plan.waitUs));assert(h.s().failure==Failure::Deadline);h.off();}
    {Harness h(Mode::VerifyExisting,100);h.run();h.authorize();assert(!h.tick(1000001,10));assert(h.s().failure==Failure::Schedule);h.off();}
    {Harness h(Mode::VerifyExisting,100);h.run();h.authorize();assert(h.tick(1000000,10));assert(!h.tick(1000000,1));assert(h.s().failure==Failure::Count);h.off();}
    {Harness h(Mode::VerifyExisting,100);h.run();h.run();auto s=h.s();assert(h.seq.predictionReceipt(1,s.ticket,s.record.planId,2,true,++h.now,safe));assert(!h.seq.measurementReceipt(1,s.ticket,false,++h.now,safe));assert(h.s().failure==Failure::Service);h.off();}
    {Harness h(Mode::Quick,100);h.authorize();assert(h.tick(1000000,10));assert(!h.tick(1000,1));assert(h.s().failure==Failure::Count);h.off();}
    for(unsigned i=0;i<9;++i){auto p=make(Mode::Quick,100);switch(i){case 0:p.prime.hardClicks=1;break;case 1:p.training.targetClicks=0;break;case 2:p.demands[1]=p.demands[0];break;case 3:p.holdouts[1].id=p.holdouts[0].id;break;case 4:p.holdouts[0].segments[1].demand=20;break;case 5:p.edgeRate=99;break;case 6:p.waitUs=0;break;case 7:p.mode=static_cast<Mode>(255);break;case 8:p.holdouts[1].segments=p.holdouts[0].segments;break;}PumpWizardSequence s;assert(!s.begin(p,policy,base(100),1,0,safe));}
    std::cout<<guards<<" denied guard combinations, 11 mid-run guard withdrawals, 9 count/clock/deadline errors, 9 invalid schedules; off-state count rejection; cancel, disconnect, zero-demand count rejection, failed prediction/measurement and no auto-resume passed.\n";
}
static void matchedEvidence(){
    constexpr DeliveryPermit permitted{{true,true,true},true,true};
    const auto b=base(100);std::array<StageRecord,6> records{};std::array<Training,6> train{};
    std::array<std::array<FlowEvidenceWindow,12>,6> windows{};
    // Use a real WP43 replay fixture and independent synthetic water amount,
    // with tickets/counts from completed shadow record equivalents.
    for(size_t i=0;i<6;++i){const size_t k=i%3;const unsigned rate=10+10*unsigned(k);uint64_t begin=1000000+i*14000000,total=500;
        auto& r=records[i];r={1,i+2,0,begin,begin+12000000,rate*12,1,StageKind::Training,k,100,true,total};
        auto& t=train[i];t.knot=k;t.run={r.ticket,0,{begin,total,true,100},windows[i].data(),12,Pattern::Regular,true,true,true,true};double volume=0;
        for(size_t j=0;j<12;++j){const uint64_t tm=begin+(j+1)*1000000;const float pressure=j%2?.25f:.15f;total+=rate;windows[i][j]={{tm,total,true,100},{pressure,tm-1000,true}};
            const double x=pressure;volume+=rate*(.27-.045-.024*x-.0015*x*x+.000685*x*x*x-.000045*x*x*x*x)*60./50.*(.82+.001*rate);}
        t.measurement={Unit::Millilitres,TemperatureSource::MeasuredCollection,10+volume,10,.01,20,.1,.001,true,true,true};
        assert(stageMatchesRun(r,t.run));}
    Fit result{};assert(fitCompletedStages(records.data(),train.data(),6,3,b,1,2,policy,permitted,result));assert(result.model.revision==2);
    const Model model=result.model;
    // Independent variable-demand holdout: actual WP43 frozen replay, bound
    // to an equivalent immutable shadow stage receipt, not a fit input.
    Plan plan{};plan.id=111;plan.count=4;const unsigned rates[]{12,0,20,25};
    std::array<FlowEvidenceWindow,4> hold{};const uint64_t begin=model.lastTrainingEnd+1000000;uint64_t total=400;double actual=0;
    for(size_t i=0;i<4;++i){const uint64_t t=begin+(i+1)*1000000;plan.segments[i]={rates[i]*2,1000000};total+=rates[i];hold[i]={{t,total,true,100},{.2f,t-1000,true}};const double x=.2;actual+=rates[i]*(.27-.045-.024*x-.0015*x*x+.000685*x*x*x-.000045*x*x*x*x)*60./50.*(.82+.001*rates[i]);}
    const StageRecord r{1,8,plan.id,begin,begin+4000000,total-400,2,StageKind::Verification,0,100,true,400};
    const Run run{8,plan.id,{begin,400,true,100},hold.data(),4,Pattern::Variable,true,true,true,true};
    Verification verification;assert(verification.begin(model,plan,8,begin-1,policy,permitted));
    auto wrong=r;wrong.clicks++;assert(!freezeCompletedStage(wrong,run,verification,r.end,permitted));
    assert(freezeCompletedStage(r,run,verification,r.end,permitted));
    SequenceSnapshot snap{};snap.state=SequenceState::AwaitPrediction;snap.record=r;snap.ticket=r.ticket;snap.session=r.session;snap.revision=r.revision;
    const Measurement measured{Unit::Millilitres,TemperatureSource::MeasuredCollection,10+actual,10,.01,20,.1,.001,true,true,true};
    assert(!measureCompletedVerification(snap,verification,measured,r.end+1,permitted));snap.state=SequenceState::AwaitMeasurement;
    assert(measureCompletedVerification(snap,verification,measured,r.end+1,permitted)&&verification.comparison().accepted);
    assert(!measureCompletedVerification(snap,verification,measured,r.end+2,permitted));
    for(unsigned i=0;i<9;++i){auto bad=records;switch(i){case 0:bad[2].ticket++;break;case 1:bad[2].session++;break;case 2:bad[2].clicks++;break;case 3:bad[2].initialTotal++;break;case 4:bad[2].end++;break;case 5:bad[2].revision++;break;case 6:bad[2].knot++;break;case 7:bad[2].complete=false;break;case 8:bad[2].kind=StageKind::Prime;break;}assert(!fitCompletedStages(bad.data(),train.data(),6,3,b,1,2,policy,permitted,result)&&result.model.revision==0);}
    std::cout<<"Actual WP43 model fit through six matched shadow records and one independently frozen variable-output holdout; nine fit provenance mismatches and premature/duplicate holdout measurement rejected.\n";
}
int main(){complete();rejection();matchedEvidence();}
