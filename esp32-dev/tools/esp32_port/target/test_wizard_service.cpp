#define main wp43_original_test_main
#include "test_pump_wizard_evidence.cpp"
#undef main
#include "WizardServiceMailbox.h"
#include <thread>
#include <atomic>
static void standalone(){
    unsigned passed=0;
    for(unsigned i=0;i<400;++i){const unsigned edges[]{50,60,100,120};Fixture f(edges[i%4],i%2?3:5,.82);Fit result{};assert(fit(f.train.data(),2*f.knots,f.knots,f.baseline,1,2,policy,permitted,result));const auto m=result.model;
        Verification existing[Holdouts],factory[Holdouts];
        for(unsigned k=0;k<Holdouts;++k){VerifyFixture e(m,k,.82); // simulate reboot: current run IDs and clock start anew
            uint64_t start=1000000+10000000ULL*k;const auto prior=e.run.initial.timeUs;e.run.id=k+1;e.run.initial.timeUs=start;for(auto& w:e.windows){w.count.timeUs=start+(w.count.timeUs-prior);w.pressure.time=start+(w.pressure.time-prior);}const auto end=e.windows.back().count.timeUs;
            assert(existing[k].begin(m,e.plan,e.run.id,start-1,policy,permitted,VerifyPurpose::Existing));assert(!existing[k].measure(e.run.id,e.plan.id,e.measurement,start,permitted));assert(existing[k].freeze(e.run,end,permitted));assert(existing[k].measure(e.run.id,e.plan.id,e.measurement,end+1,permitted));assert(existing[k].review().accepted);
            assert(factory[k].beginFactory(m.baseline,m.baselineRevision,m.edgeRate,e.plan,e.run.id,start-1,policy,permitted));assert(factory[k].freeze(e.run,end,permitted));assert(factory[k].prediction().summary.legacyMl==factory[k].prediction().summary.candidateMl);assert(factory[k].measure(e.run.id,e.plan.id,measured(e.old,false),end+1,permitted));assert(factory[k].review().accepted);passed+=2;
        }
        assert(acceptedExistingHoldouts(m,existing,Holdouts,policy));assert(acceptedFactoryHoldouts(m.baseline,1,m.edgeRate,factory,Holdouts,policy));assert(!acceptedHoldouts(m,existing,Holdouts,policy));assert(!acceptedExistingHoldouts(m,factory,Holdouts,policy));assert(!acceptedFactoryHoldouts(m.baseline,2,m.edgeRate,factory,Holdouts,policy));auto changed=policy;changed.maxRunUs--;assert(!acceptedExistingHoldouts(m,existing,Holdouts,changed));assert(!acceptedFactoryHoldouts(m.baseline,1,m.edgeRate,factory,Holdouts,changed));
        Verification repeated[Holdouts]={existing[0],existing[0],existing[2]};assert(!acceptedExistingHoldouts(m,repeated,Holdouts,policy));
    }
    std::cout<<passed<<" standalone existing/factory frozen holdouts, 400 batches each, reboot-local IDs, wrong mode/revision and duplicate rejection passed.\n";
}
static void bridge(){
    WizardServiceMailbox m;PumpWizardSequence sequence;SequenceSnapshot s{};assert(m.publishSnapshot(sequence));assert(!m.publishSnapshot(sequence));assert(m.takeSnapshot(s)&&s.state==SequenceState::Idle);assert(!m.takeSnapshot(s));
    assert(!m.submit({}));assert(m.submit({1,2,0,0,ReceiptKind::Measurement,true}));assert(!m.submit({1,3,0,0,ReceiptKind::Review,true}));assert(!m.consume(sequence,1,{}));assert(sequence.snapshot().state==SequenceState::Idle&&sequence.snapshot().shadowDemand==0);
    s.state=SequenceState::AwaitMeasurement;s.session=1;s.ticket=2;s.record.session=1;s.record.ticket=2;s.record.complete=true;s.record.kind=StageKind::Training;
    MeasurementEntry e{1,2,Unit::Millilitres,TemperatureSource::MeasuredCollection,50,10,.01,20,.1,.001};Measurement out{};Normalized n{};
    for(unsigned mask=0;mask<7;++mask){assert(!validateEntry(s,e,{bool(mask&1),bool(mask&2),bool(mask&4)},policy,out,n));}
    assert(validateEntry(s,e,{true,true,true},policy,out,n)&&n.ml==40);
    auto bad=e;bad.ticket++;assert(!validateEntry(s,bad,{true,true,true},policy,out,n));s.state=SequenceState::Running;assert(!validateEntry(s,e,{true,true,true},policy,out,n));
    WizardSlot<ServiceReceipt> slot;constexpr uint64_t N=100000;std::thread producer([&]{for(uint64_t i=1;i<=N;++i){ServiceReceipt r{i,i*2,i*3,uint32_t(i),ReceiptKind::Prediction,true};while(!slot.publish(r))std::this_thread::yield();}});
    for(uint64_t i=1;i<=N;++i){ServiceReceipt r{};while(!slot.take(r))std::this_thread::yield();assert(r.session==i&&r.ticket==i*2&&r.planId==i*3&&r.revision==i&&r.accepted);}producer.join();
    std::cout<<N<<" SPSC threaded transfers, full slot drops, stale/non-authorizing receipts, seven missing provenance permutations passed.\n";
}
static void actualSequence(){
    const LocalGuards safe{true,true,true,true,true,true,true,true,true,true,true};
    SequencePlan p{};p.mode=Mode::VerifyExisting;p.prime={25,10,12,2000000};p.edgeRate=100;p.baselineRevision=1;p.existingRevision=2;p.settleUs=200000;p.waitUs=10000000;p.maxSessionUs=300000000;p.verificationHardClicks=200;
    for(size_t i=0;i<Holdouts;++i){auto& h=p.holdouts[i];h.id=100+i;h.count=4;h.segments[0]={20+unsigned(i)*5,1000000};h.segments[1]={0,1000000};h.segments[2]={40,1000000};h.segments[3]={60,1000000};}
    for(unsigned trial=0;trial<1000;++trial){PumpWizardSequence seq;WizardServiceMailbox box;uint64_t now=1,total=0;const auto count=[&]{return CountSnapshot{now,total,true,100};};
        assert(seq.begin(p,policy,{50,.27f,-.2f,12.f},1,now,safe));
        auto snap=seq.snapshot();assert(box.submit({1,snap.ticket,0,0,ReceiptKind::Measurement,true}));assert(!box.consume(seq,now,safe)&&seq.snapshot().shadowDemand==0);
        assert(seq.authorize(1,snap.ticket,true,now,count(),safe));now+=1000000;total+=10;assert(seq.tick(now,count(),safe));now+=p.settleUs;assert(seq.tick(now,count(),safe));
        for(size_t i=0;i<Holdouts;++i){snap=seq.snapshot();assert(snap.state==SequenceState::AwaitReady);assert(seq.authorize(1,snap.ticket,true,now,count(),safe));for(unsigned j=0;j<4;++j){now+=1000000;total+=j==1?0:10;assert(seq.tick(now,count(),safe));}now+=p.settleUs;assert(seq.tick(now,count(),safe));
            assert(box.publishSnapshot(seq)&&box.takeSnapshot(snap));assert(snap.state==SequenceState::AwaitPrediction&&snap.shadowDemand==0);
            assert(box.submit({1,snap.ticket,snap.record.planId,3,ReceiptKind::Prediction,true}));assert(!box.consume(seq,now,safe));
            assert(box.submit({1,snap.ticket,snap.record.planId,2,ReceiptKind::Prediction,true}));assert(box.consume(seq,++now,safe));
            assert(box.publishSnapshot(seq)&&box.takeSnapshot(snap));assert(snap.state==SequenceState::AwaitMeasurement);
            assert(box.submit({1,snap.ticket,0,0,ReceiptKind::Measurement,true}));assert(box.consume(seq,++now,safe));assert(seq.snapshot().shadowDemand==0);
            assert(box.submit({1,snap.ticket,0,0,ReceiptKind::Measurement,true}));assert(!box.consume(seq,now,safe));
        }
        snap=seq.snapshot();assert(snap.state==SequenceState::AwaitReview);assert(box.submit({1,snap.ticket,0,0,ReceiptKind::Review,true}));assert(box.consume(seq,++now,safe));assert(seq.snapshot().state==SequenceState::PreviewDone&&seq.snapshot().shadowDemand==0);
    }
    std::cout<<"1000 shadow sequences via receipt mailbox; 3000 prediction/measurement transitions and duplicate/wrong-revision rejection passed.\n";
}
static void replayEquivalence(){
    unsigned windows=0;
    for(unsigned i=0;i<400;++i){const unsigned edges[]{50,60,100,120};Fixture f(edges[i%4],i%2?3:5,.82+double(i%40)*.001);Fit fitResult{};assert(fit(f.train.data(),2*f.knots,f.knots,f.baseline,1,2,policy,permitted,fitResult));const auto& m=fitResult.model;
        for(unsigned j=0;j<Holdouts;++j){VerifyFixture e(m,j,f.offset);Summary s{};assert(replay(e.run,m.baseline,policy,s,&m,&e.plan));PumpRegulation pump(m.baseline);FlowAccounting account(policy.maxIntervalUs);assert(account.begin(e.run.initial));double old=0,next=0;for(const auto& w:e.windows){auto a=account.update(w.count,w.pressure.value,pump);assert(a.valid);double factor=1;const double rate=double(a.clicks)*1000000./double(a.elapsedUs);if(a.clicks)assert(m.correction(rate,w.pressure.value,factor));old+=a.ml;next+=double(a.ml)*factor;++windows;}assert(s.legacyMl==old&&s.candidateMl==next);}
    }
    std::cout<<windows<<" exact interval interpolation comparisons against checked public correction path passed.\n";
}
int main(){standalone();bridge();actualSequence();replayEquivalence();}
