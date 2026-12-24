#define main original_evidence_main
#include "test_pump_wizard_evidence.cpp"
#undef main
#include "WizardRuntimeHandoff.h"
#include "WizardServiceCoordinator.h"
constexpr MeasurementProvenance provenance{true,true,true};
static MeasurementEntry entry(const SequenceSnapshot& s,const Measurement& m){return {s.session,s.ticket,m.unit,m.source,m.gross,m.tare,m.resolution,m.collectionC,m.temperatureUncertaintyC,m.instrumentUncertainty};}
static SequenceSnapshot snap(const Run& r,StageKind kind,size_t index,size_t total,size_t knot,uint32_t revision,SequenceState state){
    SequenceSnapshot s{};s.session=1;s.ticket=r.id;s.index=index;s.total=total;s.kind=kind;s.knot=knot;s.revision=revision;s.state=state;
    const auto end=r.windows[r.count-1].count;
    s.record={1,r.id,r.planId,r.initial.timeUs,end.timeUs,end.total-r.initial.total,revision,kind,knot,r.initial.edgeRate,true,r.initial.total};return s;
}
static SequencePlan makePlan(const Model& m,Mode mode){SequencePlan p{};p.mode=mode;p.prime={25,10,12,2000000};p.training={50,30,500,15000000};p.demands={20,40,60,80,100};p.edgeRate=m.edgeRate;p.baselineRevision=1;p.existingRevision=2;p.settleUs=200000;p.waitUs=10000000;p.maxSessionUs=300000000;p.verificationHardClicks=500;for(size_t i=0;i<Holdouts;++i){VerifyFixture e(m,i,.82);p.holdouts[i]=e.plan;}return p;}
static void verification(WizardCaptureService& service,const Model& m,const SequencePlan& p,bool factory,bool bad=false){
    ServiceReceipt receipt{};SequenceSnapshot s{};
    for(unsigned k=0;k<Holdouts;++k){VerifyFixture e(m,k,.82);s=snap(e.run,StageKind::Verification,1+p.trainingCount()+k,p.stages(),0,factory?1:2,SequenceState::AwaitReady);
        auto wrong=e.plan;wrong.segments[0].demand++;assert(!service.prepare(s,wrong,e.run.initial.timeUs-1,permitted));assert(service.prepare(s,e.plan,e.run.initial.timeUs-1,permitted));assert(!service.prepare(s,e.plan,e.run.initial.timeUs-1,permitted));s.state=SequenceState::AwaitPrediction;
        auto measurement=entry(s,factory?measured(e.old,false):e.measurement);if(bad&&k==0)measurement.gross*=1.2;
        assert(!service.measure(s,measurement,provenance,s.record.end+1,permitted,receipt));assert(service.freeze(s,e.run,s.record.end,permitted,receipt));assert(receipt.kind==ReceiptKind::Prediction&&receipt.accepted);
        const auto prediction=service.verification(k)->prediction();assert(std::fabs(prediction.summary.candidateMl-(factory?e.old:e.next))<.001);
        assert(!service.measure(s,measurement,provenance,s.record.end+1,permitted,receipt));s.state=SequenceState::AwaitMeasurement;
        assert(service.measure(s,measurement,provenance,s.record.end+1,permitted,receipt));assert(!service.measure(s,measurement,provenance,s.record.end+2,permitted,receipt));assert(service.verification(k)->prediction().summary.candidateMl==prediction.summary.candidateMl);}
    s.state=SequenceState::AwaitReview;assert(service.review(s,receipt));assert(receipt.accepted==!bad);assert(service.state()==(bad?WizardCaptureState::Failed:WizardCaptureState::Complete));assert(!service.review(s,receipt));
}
static void integrated(bool coordinated=false){
    const LocalGuards guards{true,true,true,true,true,true,true,true,true,true,true};
    for(unsigned edge:{50u,60u,100u,120u})for(auto mode:{Mode::Quick,Mode::Comprehensive,Mode::VerifyExisting}){
        Fixture f(edge,mode==Mode::Comprehensive?5:3,.82);Fit reference{};assert(fit(f.train.data(),f.knots*2,f.knots,f.baseline,1,2,policy,permitted,reference));auto p=makePlan(reference.model,mode);p.training.targetClicks=60;p.training.hardClicks=110;
        const bool factory=mode==Mode::VerifyExisting;if(factory)p.existingRevision=1;
        std::array<FlowEvidenceWindow,120> pool{};PumpWizardSequence sequence;WizardCaptureService service;WizardServiceMailbox box;WizardRuntimeHandoff join;ServiceReceipt receipt{};WizardUiApi api;WizardServiceCoordinator coordinator(service,box,join,api,250000);uint64_t now=1000,total=0;
        assert(sequence.begin(p,policy,f.baseline,1,now,guards));if(coordinated)assert(coordinator.begin(1,p,policy,f.baseline,factory?0:2,nullptr,factory?nullptr:pool.data(),factory?0:pool.size(),permitted));
        else assert(service.begin(1,p,policy,f.baseline,factory?0:2,nullptr,factory?nullptr:pool.data(),factory?0:pool.size(),permitted));
        auto count=[&]{return CountSnapshot{now,total,true,edge};};
        auto tick=[&](uint64_t dt,unsigned clicks){now+=dt;total+=clicks;assert(sequence.tick(now,count(),guards));};
        auto consume=[&]{assert(box.consume(sequence,++now,guards));assert(sequence.snapshot().shadowDemand==0);};
        auto acknowledge=[&]{assert(box.submit(receipt));consume();};
        auto publish=[&](const Run* run=nullptr){assert(coordinator.poll(sequence.snapshot(),run,provenance,permitted,now));};
        auto measureUi=[&](const Run* run,double actual,bool frozen){publish(run);char out[4096],body[512];constexpr VerifiedAccess owner{true,true,true,true,true};
            const auto current=sequence.snapshot();const auto m=entry(current,measured(actual,false));
            const int n=std::snprintf(body,sizeof body,"[\"%llu\",\"%llu\",%u,%u,%.17g,%.17g,%.17g,%.17g,%.17g,%.17g]",static_cast<unsigned long long>(m.session),static_cast<unsigned long long>(m.ticket),unsigned(m.unit),unsigned(m.source),m.gross,m.tare,m.resolution,m.collectionC,m.temperatureUncertaintyC,m.instrumentUncertainty);assert(n>0&&size_t(n)<sizeof body);
            assert(api.handle({ApiMethod::Get,"/api/v1/calibration",{},{}},owner,now,out,sizeof out).status==200);assert(std::strstr(out,"\"can_measure\":true"));if(frozen)assert(std::strstr(out,"\"actual_ml\":null"));
            ProfileApiRequest req{ApiMethod::Post,"/api/v1/calibration/measurement","application/json",{body,size_t(n)}};assert(api.handle(req,{true,true,false,false,false},now,out,sizeof out).status==403);assert(api.handle(req,owner,now,out,sizeof out).status==202);assert(api.handle(req,owner,now,out,sizeof out).status==409);consume();};
        for(size_t i=0;i<p.stages();++i){auto s=sequence.snapshot();assert(s.state==SequenceState::AwaitReady&&s.index==i);Plan planned{};if(s.kind==StageKind::Verification){assert(sequence.plannedVerification(s.session,s.ticket,planned));assert(!join.authorize(sequence,s.session,s.ticket,true,now,count(),guards));assert(join.offer(sequence));assert(!join.offer(sequence));assert(!join.authorize(sequence,s.session,s.ticket,true,now,count(),guards));if(coordinated)publish();else assert(join.prepare(service,now,permitted));assert(!join.prepare(service,now,permitted));}
            assert(!join.authorize(sequence,s.session,s.ticket,false,now,count(),guards));assert(join.authorize(sequence,s.session,s.ticket,true,now,count(),guards));const auto initial=count();std::array<FlowEvidenceWindow,12> windows{},recorded{};WizardStageRecorder recorder;size_t n=0;double actual=0;
            if(s.kind!=StageKind::Prime)assert(recorder.begin(sequence.snapshot(),initial,policy,guards,permitted,true,recorded.data(),recorded.size()));
            if(s.kind==StageKind::Prime)tick(1000000,10);
            else if(s.kind==StageKind::Training){unsigned rate=unsigned(s.knot+1)*10;while(sequence.snapshot().state==SequenceState::Running){tick(1000000,rate);windows[n++]={count(),{.2f,now-1000,true}};actual+=rate*perClick(.2f,f.baseline.mainsHz)*trueFactor(rate,.82);}}
            else{const size_t k=i-1-p.trainingCount();VerifyFixture fixture(reference.model,unsigned(k),.82);uint64_t last=fixture.run.initial.total;for(size_t j=0;j<planned.count;++j){const auto next=fixture.windows[j].count.total;const unsigned rate=unsigned(next-last);last=next;tick(planned.segments[j].durationUs,rate);windows[n++]={count(),{.2f,now-1000,true}};actual+=rate*perClick(.2f,f.baseline.mainsHz)*(factory?1:trueFactor(rate,.82));}}
            if(s.kind!=StageKind::Prime){for(size_t j=0;j<n;++j)assert(recorder.append(windows[j].count,windows[j].pressure,guards,permitted,true));assert(recorder.seal(sequence.snapshot(),guards,permitted,true));}
            tick(p.settleUs,0);s=sequence.snapshot();assert(!s.shadowDemand);if(s.kind==StageKind::Prime||i==0)continue;
            const auto* captured=recorder.run(s.session,s.ticket);assert(captured&&captured->count==n&&stageMatchesRun(s.record,*captured));assert(!recorder.run(s.session,s.ticket+1));Run r=*captured;
            if(coordinated){if(i<=p.trainingCount()){measureUi(&r,actual,false);if(i==p.trainingCount()){publish();consume();}}
                else{publish(&r);consume();measureUi(nullptr,actual,true);}}
            else if(i<=p.trainingCount()){assert(service.training(s,r,entry(s,measured(actual,false)),provenance,permitted,receipt));acknowledge();if(i==p.trainingCount()){assert(service.fitCandidate(sequence.snapshot(),permitted,receipt));acknowledge();}}
            else{assert(service.freeze(s,r,now,permitted,receipt));acknowledge();s=sequence.snapshot();assert(service.measure(s,entry(s,measured(actual,false)),provenance,++now,permitted,receipt));acknowledge();}
        }
        if(coordinated){publish();consume();publish();assert(service.state()==WizardCaptureState::Complete);}
        else{assert(service.review(sequence.snapshot(),receipt)&&receipt.accepted);acknowledge();}assert(sequence.snapshot().state==SequenceState::PreviewDone);
    }
    std::cout<<"Capture recorder: exact stage boundary, session and ticket joins passed.\n";
    std::cout<<(coordinated?"12 complete shadow sessions via coordinated measurement API, frozen predictions and controller receipts across all four event paths.\n":"12 complete actual shadow-controller sessions with service receipt mailbox, local authorization and schedule joins across all four event paths.\n");
}
#ifndef WP48_CAPTURE_MAIN
#define WP48_CAPTURE_MAIN main
#endif
int WP48_CAPTURE_MAIN(){integrated();integrated(true);size_t highWater=0;unsigned trained=0;
    for(unsigned i=0;i<400;++i){const unsigned edges[]{50,60,100,120};Fixture f(edges[i%4],i%2?5:3,.82);Fit reference{};assert(fit(f.train.data(),f.knots*2,f.knots,f.baseline,1,2,policy,permitted,reference));const auto& m=reference.model;
        auto p=makePlan(m,f.knots==3?Mode::Quick:Mode::Comprehensive);std::array<FlowEvidenceWindow,120> pool{};WizardCaptureService service;assert(service.begin(1,p,policy,f.baseline,2,nullptr,pool.data(),pool.size(),permitted));
        ServiceReceipt receipt{};SequenceSnapshot s{};
        // Existing fixture orders second sweep differently. Generate the
        // controller-required order, with chronological tickets and time.
        for(size_t j=0;j<p.trainingCount();++j){size_t k=p.knot(j);auto t=f.train[k];std::array<FlowEvidenceWindow,12> copy=f.windows[k];const uint64_t start=1000000+j*14000000;const auto before=t.run.initial.timeUs;t.run.initial.timeUs=start;t.run.id=j+2;for(auto& w:copy){w.count.timeUs=start+w.count.timeUs-before;w.pressure.time=start+w.pressure.time-before;}t.run.windows=copy.data();s=snap(t.run,StageKind::Training,j+1,p.stages(),k,1,SequenceState::AwaitMeasurement);auto value=entry(s,t.measurement);auto stale=value;stale.ticket++;assert(!service.training(s,t.run,stale,provenance,permitted,receipt));assert(service.training(s,t.run,value,provenance,permitted,receipt));assert(!service.training(s,t.run,value,provenance,permitted,receipt));copy.fill({});++trained;}
        highWater=std::max(highWater,service.retainedWindows());s.state=SequenceState::AwaitFit;assert(service.fitCandidate(s,permitted,receipt));assert(service.retainedWindows()==0);const auto model=service.fitReport().model;for(size_t k=0;k<f.knots;++k)assert(std::fabs(model.knots[k].factor-m.knots[k].factor)<1e-6);verification(service,model,p,false);
        auto standalone=makePlan(model,Mode::VerifyExisting);WizardCaptureService existing;assert(existing.begin(1,standalone,policy,f.baseline,0,&model,nullptr,0,permitted));verification(existing,model,standalone,false);
        standalone.existingRevision=1;WizardCaptureService factory;assert(factory.begin(1,standalone,policy,f.baseline,0,nullptr,nullptr,0,permitted));verification(factory,model,standalone,true);
    }
    Fixture f(100,3,.82);Fit result{};assert(fit(f.train.data(),6,3,f.baseline,1,2,policy,permitted,result));auto p=makePlan(result.model,Mode::Quick);FlowEvidenceWindow small[1]{};WizardCaptureService overflow;assert(overflow.begin(1,p,policy,f.baseline,2,nullptr,small,1,permitted));auto r=f.train[0].run;auto s=snap(r,StageKind::Training,1,p.stages(),0,1,SequenceState::AwaitMeasurement);ServiceReceipt receipt{};assert(!overflow.training(s,r,entry(s,f.train[0].measurement),provenance,permitted,receipt));assert(overflow.state()==WizardCaptureState::Failed&&!overflow.retainedWindows());assert(!overflow.begin(1,p,policy,f.baseline,2,nullptr,small,1,permitted));
    auto standalone=makePlan(result.model,Mode::VerifyExisting);standalone.existingRevision=1;WizardCaptureService failure;assert(failure.begin(1,standalone,policy,f.baseline,0,nullptr,nullptr,0,permitted));verification(failure,result.model,standalone,true,true);
    std::cout<<"1200 complete service sessions through trusted shadow records; "<<trained<<" captured training records; 3600 frozen holdouts; peak "<<highWater<<" retained windows; stale, duplicate, capacity and failed holdout rejection passed.\n";
    std::cout<<"Host sizeof service "<<sizeof(WizardCaptureService)<<", window "<<sizeof(FlowEvidenceWindow)<<"; no heap allocation in service; standalone requires no capture pool.\n";
    return 0;
}
