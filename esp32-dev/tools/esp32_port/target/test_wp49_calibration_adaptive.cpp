#define WP48_CAPTURE_MAIN wp48_capture_main
#include "test_wizard_capture.cpp"
#undef WP48_CAPTURE_MAIN
#include "PumpCalibrationRegistry.h"
#include "PumpMaintenanceSession.h"
#include "AdaptiveProfilePreview.h"
#include "PatternCalibrationPreview.h"
#include "ProfileSlotIo.h"
#include "NativeProfileJson.h"
#include "ProfileApi.h"
#include "WizardUiApi.h"
#include <vector>
#include <random>
using R=JournalResult;
constexpr ReviewPermit review{true,true,true,true,true};
constexpr BootStoragePermit bootPermit{true,true,true};
static MaintenanceStoragePermit storePermit(){MaintenanceStoragePermit p{true,true,true,{}};p.view.mode=MachineMode::Storage;return p;}
struct Slots {
    std::vector<uint8_t> bytes[2];bool present[2]{};size_t cut=SIZE_MAX;unsigned writes=0;bool failReadback=false;
    SlotRead read(int n,uint8_t* out,size_t cap,size_t& size){size=0;if(!present[n])return SlotRead::Missing;if(bytes[n].size()>cap)return SlotRead::Invalid;size=bytes[n].size();if(size)std::memcpy(out,bytes[n].data(),size);return SlotRead::Ok;}
    SlotMatch matches(int n,const uint8_t* b,size_t size){if(failReadback)return SlotMatch::IoError;return present[n]&&bytes[n].size()==size&&!std::memcmp(b,bytes[n].data(),size)?SlotMatch::Equal:SlotMatch::Different;}
    bool write(int n,const uint8_t* b,size_t size){++writes;present[n]=true;bytes[n].assign(b,b+std::min(size,cut));return cut>=size;}
};
static void complete(WizardCaptureService& service,Fixture& f,bool bad=false){
    Fit result{};assert(fit(f.train.data(),6,3,f.baseline,1,2,policy,permitted,result));auto p=makePlan(result.model,Mode::Quick);
    std::array<FlowEvidenceWindow,120> pool{};assert(service.begin(1,p,policy,f.baseline,2,nullptr,pool.data(),pool.size(),permitted));SequenceSnapshot s{};ServiceReceipt receipt{};
    for(size_t j=0;j<p.trainingCount();++j){size_t k=p.knot(j);auto t=f.train[k];auto copy=f.windows[k];const uint64_t start=1000000+j*14000000,before=t.run.initial.timeUs;t.run.initial.timeUs=start;t.run.id=j+2;for(auto& w:copy){w.count.timeUs=start+w.count.timeUs-before;w.pressure.time=start+w.pressure.time-before;}t.run.windows=copy.data();s=snap(t.run,StageKind::Training,j+1,p.stages(),k,1,SequenceState::AwaitMeasurement);assert(service.training(s,t.run,entry(s,t.measurement),provenance,permitted,receipt));}
    s.state=SequenceState::AwaitFit;assert(service.fitCandidate(s,permitted,receipt));verification(service,service.fitReport().model,p,false,bad);
}
static void registry(const char* dir){
    for(unsigned edge:{50u,60u,100u,120u}){
        Fixture f(edge,3,.82);WizardCaptureService service,bad;complete(service,f);complete(bad,f,true);
        PumpCalibrationRegistry r(f.baseline,1,edge,policy);PumpCalibrationJournal j;Slots io;
        assert(r.observationRevision()==1&&!r.observationModel());assert(j.boot(io,r,bootPermit)==R::Empty);
        assert(!r.stage(0,bad,review));assert(!r.stage(1,service,review));
        for(unsigned mask=0;mask<31;++mask){ReviewPermit g{bool(mask&1),bool(mask&2),bool(mask&4),bool(mask&8),bool(mask&16)};assert(!r.stage(0,service,g));}
        assert(r.stage(0,service,review)&&r.pendingRevision()==2&&r.observationRevision()==1);assert(j.commit(io,r,storePermit())==R::Conflict);
        assert(!r.approve(1,2,review)&&!r.approve(0,3,review));assert(r.discard(0,2,review));assert(r.stage(0,service,review));
        for(unsigned mask=0;mask<31;++mask){ReviewPermit g{bool(mask&1),bool(mask&2),bool(mask&4),bool(mask&8),bool(mask&16)};assert(!r.approve(0,2,g));}
        assert(r.approve(0,2,review)&&r.observationRevision()==2&&r.generation()==1);assert(!r.stage(1,service,review));
        VerifyFixture v(*r.observationModel(),0,.82);Summary corrected{};assert(r.observe(v.run,corrected)&&std::fabs(corrected.candidateMl-v.next)<.001);
        for(unsigned mask=0;mask<31;++mask){auto p=storePermit();p.localMaintenance=mask&1;p.exclusiveIo=mask&2;p.outputsOff=mask&4;p.view.mode=mask&8?MachineMode::Storage:MachineMode::Idle;p.view.grant.allowed=!(mask&16);assert(j.commit(io,r,p)==R::Busy);}assert(!io.writes);
        assert(j.commit(io,r,storePermit())==R::Ok);assert(j.commit(io,r,storePermit())==R::Unchanged&&io.writes==1);
        auto first=io.bytes[0];assert(r.factory(1,review)&&r.observationRevision()==1&&r.generation()==2);assert(r.observe(v.run,corrected)&&corrected.candidateMl==corrected.legacyMl);assert(j.commit(io,r,storePermit())==R::Ok);auto second=io.bytes[1];
        assert(r.rollback(2,review)&&r.observationRevision()==2&&r.generation()==3&&r.highestRevision()==2);
        for(size_t cut=0;cut<PumpCalibrationRegistry::ImageSize;++cut){auto interrupted=io;interrupted.cut=cut;PumpCalibrationJournal writer;PumpCalibrationRegistry recovered(f.baseline,1,edge,policy);assert(writer.boot(interrupted,recovered,bootPermit)==R::Ok&&recovered.generation()==2);assert(writer.commit(interrupted,r,storePermit())==R::IoError&&interrupted.bytes[1]==second);PumpCalibrationJournal reader;PumpCalibrationRegistry reload(f.baseline,1,edge,policy);assert(reader.boot(interrupted,reload,bootPermit)==R::Ok&&reload.generation()==2&&reload.observationRevision()==1);}
        for(size_t bit=0;bit<second.size()*8;++bit){auto damaged=io;damaged.bytes[1][bit/8]^=uint8_t(1u<<(bit%8));PumpCalibrationRegistry reload(f.baseline,1,edge,policy);PumpCalibrationJournal reader;assert(reader.boot(damaged,reload,bootPermit)==R::Ok&&reload.generation()==1&&reload.observationRevision()==2);}
        assert(j.commit(io,r,storePermit())==R::Ok);PumpCalibrationRegistry reload(f.baseline,1,edge,policy);PumpCalibrationJournal reader;assert(reader.boot(io,reload,bootPermit)==R::Ok&&reload.generation()==3&&reload.observationRevision()==2);assert(reload.observationModel()->knots[0].factor==r.observationModel()->knots[0].factor);
        auto changed=f.baseline;changed.zeroFlowPerClick+=.01f;PumpCalibrationRegistry incompatible(changed,1,edge,policy);PumpCalibrationJournal rejected;assert(rejected.boot(io,incompatible,bootPermit)==R::Corrupt);
        auto standalone=makePlan(service.fitReport().model,Mode::VerifyExisting);standalone.existingRevision=1;WizardCaptureService factory;assert(factory.begin(1,standalone,policy,f.baseline,0,nullptr,nullptr,0,permitted));verification(factory,service.fitReport().model,standalone,true);assert(!reload.stage(3,factory,review));
        if(edge==100){std::string a=std::string(dir)+"/gpc-a",b=std::string(dir)+"/gpc-b";ProfileSlotIo fs(a.c_str(),b.c_str());PumpCalibrationRegistry fresh(f.baseline,1,edge,policy);PumpCalibrationJournal journal;assert(journal.boot(fs,fresh,bootPermit)==R::Empty);assert(journal.commit(fs,r,storePermit())==R::Ok);PumpCalibrationRegistry disk(f.baseline,1,edge,policy);PumpCalibrationJournal read;assert(read.boot(fs,disk,bootPermit)==R::Ok&&disk.observationRevision()==2&&disk.generation()==3);}
        assert(first.size()==PumpCalibrationRegistry::ImageSize);
        PumpCalibrationRegistry tx(f.baseline,1,edge,policy);PumpCalibrationJournal tj;Slots ts;
        assert(tj.boot(ts,tx,bootPermit)==R::Empty&&tx.stage(0,service,review));
        auto denied=storePermit();denied.outputsOff=false;
        assert(tx.changeDurably(tj,ts,CalibrationChange::Approve,0,2,review,denied)==R::Busy&&!ts.writes&&tx.observationRevision()==1);
        assert(tx.changeDurably(tj,ts,CalibrationChange::Approve,0,2,review,storePermit())==R::Ok&&tx.observationRevision()==2&&tx.generation()==1);
        for(size_t cut=0;cut<PumpCalibrationRegistry::ImageSize;++cut){
            auto interrupted=ts;interrupted.cut=cut;PumpCalibrationRegistry current(f.baseline,1,edge,policy);PumpCalibrationJournal journal;
            assert(journal.boot(interrupted,current,bootPermit)==R::Ok&&current.observationRevision()==2);
            assert(current.changeDurably(journal,interrupted,CalibrationChange::Factory,1,0,review,storePermit())==R::IoError);
            assert(current.recoveryRequired()&&current.generation()==1&&current.observationRevision()==1&&!current.observationModel());
            assert(current.changeDurably(journal,interrupted,CalibrationChange::Factory,1,0,review,storePermit())==R::Conflict);
            PumpCalibrationRegistry restored(f.baseline,1,edge,policy);PumpCalibrationJournal reader;
            assert(reader.boot(interrupted,restored,bootPermit)==R::Ok&&restored.observationRevision()==2&&restored.generation()==1);
        }
        // Full write may have reached storage even if readback fails. In
        // that case do not claim a rollback; require boot reconciliation.
        auto ambiguous=ts;PumpCalibrationRegistry blocked(f.baseline,1,edge,policy);PumpCalibrationJournal bj;
        assert(bj.boot(ambiguous,blocked,bootPermit)==R::Ok);ambiguous.failReadback=true;
        assert(blocked.changeDurably(bj,ambiguous,CalibrationChange::Factory,1,0,review,storePermit())==R::IoError&&blocked.recoveryRequired()&&!blocked.observationModel());
        ambiguous.failReadback=false;PumpCalibrationRegistry reconciled(f.baseline,1,edge,policy);PumpCalibrationJournal rj;
        assert(rj.boot(ambiguous,reconciled,bootPermit)==R::Ok&&reconciled.generation()==2&&reconciled.observationRevision()==1);
        assert(tx.changeDurably(tj,ts,CalibrationChange::Factory,1,0,review,storePermit())==R::Ok&&tx.observationRevision()==1);
        assert(tx.changeDurably(tj,ts,CalibrationChange::Rollback,2,0,review,storePermit())==R::Ok&&tx.observationRevision()==2);
        PumpCalibrationRegistry txReload(f.baseline,1,edge,policy);PumpCalibrationJournal txReader;
        assert(txReader.boot(ts,txReload,bootPermit)==R::Ok&&txReload.generation()==3&&txReload.observationRevision()==2);
    }
    std::cout<<"Four electrical paths: durable approve/factory/rollback and 1200 additional torn-write recovery cases; reviewed-candidate approval/discard, factory rollback, standalone/failed review rejection, 372 denied permits, "<<4*PumpCalibrationRegistry::ImageSize<<" torn writes, "<<4*PumpCalibrationRegistry::ImageSize*8<<" bit corruptions, incompatible baseline and POSIX readback passed. Registry="<<sizeof(PumpCalibrationRegistry)<<" B, journal="<<sizeof(PumpCalibrationJournal)<<" B.\n";
}
static constexpr PhaseLimits limits{12,12,100,200,180000,85,98};
static NativeRecipe recipe(){NativeRecipe r{};assert(r.name.assign("Adaptive",8));auto& p=r.program;p.count=3;p.stop.timeMs=30000;p.phases[0].meta.pressureMode=true;p.phases[0].end=2;p.phases[0].stop.timeMs=1000;p.phases[1].meta.pressureMode=true;p.phases[1].meta.preinfusionFinished=true;p.phases[1].end=9;p.phases[1].transitionMs=5000;p.phases[1].stop.timeMs=7000;p.phases[2].end=2;p.phases[2].restriction=9;p.phases[2].stop.timeMs=22000;p.adaptive={1,5,200,2000,.8f,3.5f,.5f,1.f};return r;}
static std::string encode(const NativeRecipe& r){char bytes[10240];size_t n=0;assert(NativeProfileJson::encode(r,limits,bytes,sizeof bytes,n)==NativeJsonResult::Ok&&n<=NativeProfileJson::MaxEncodedBytes);return {bytes,n};}
static bool decode(const std::string& s,NativeRecipe& r){return NativeProfileJson::decode(s.data(),s.size(),limits,r)==NativeJsonResult::Ok;}
static void adaptive(){
    auto r=recipe();auto json=encode(r);NativeRecipe loaded{};assert(decode(json,loaded)&&encode(loaded)==json&&json.find("gaggia-native-v3")!=std::string::npos);
    for(size_t n=0;n<json.size();++n){assert(!decode(json.substr(0,n),loaded));assert(encode(loaded)==json);}
    for(unsigned i=0;i<1000;++i){auto x=r;x.program.adaptive.minFlow=.5f+float(i%100)*.001f;x.program.adaptive.maxFlow=3.5f+float(i%73)*.01f;auto text=encode(x);assert(decode(text,loaded)&&encode(loaded)==text);}
    for(unsigned i=0;i<12;++i){auto bad=r;auto& p=bad.program;auto& a=p.adaptive;switch(i){case 0:a.learning=2;break;case 1:a.minSamples=17;break;case 2:a.spacingMs=0;break;case 3:a.windowMs=8000;break;case 4:a.minFlow=NAN;break;case 5:a.maxFlow=13;break;case 6:a.maxSpread=0;break;case 7:a.slewPerSecond=0;break;case 8:p.phases[1].meta.preinfusionFinished=false;break;case 9:p.phases[1].meta.soakEnabled=true;break;case 10:p.phases[2].restriction=-1;break;case 11:p.phases[2].meta.pressureMode=true;break;}assert(!LegacyProgram::validate(p,limits));}
    auto conventional=r;conventional.program.adaptive={};auto old=encode(conventional);assert(old.find("gaggia-native-v1")!=std::string::npos);
    ProfileLibrary bank(limits),recovered(limits);uint32_t id=0;assert(bank.create(0,conventional.name,conventional.program,id)==ProfileResult::Ok);std::array<uint8_t,ProfileLibrary::MaxImage> a{},b{},c{};size_t na=0,nb=0,nc=0;assert(bank.encode(a.data(),a.size(),na)&&a[3]=='1');assert(bank.create(1,r.name,r.program,id)==ProfileResult::Ok);assert(bank.encode(b.data(),b.size(),nb)&&b[3]=='3');
    for(size_t cut=0;cut<nb;++cut)assert(recovered.recover(a.data(),na,b.data(),cut)==ProfileLibrary::Recovery::First);
    assert(recovered.recover(a.data(),na,b.data(),nb)==ProfileLibrary::Recovery::Second&&recovered.find(2)->program.adaptive.learning==1);assert(recovered.encode(c.data(),c.size(),nc)&&nc==nb&&!std::memcmp(b.data(),c.data(),nb));
    for(size_t bit=0;bit<nb*8;++bit){b[bit/8]^=uint8_t(1u<<(bit%8));assert(!recovered.restore(b.data(),nb));b[bit/8]^=uint8_t(1u<<(bit%8));}
    ProfileLibrary full(limits);auto max=r;char name[96];std::memset(name,'x',sizeof name);assert(max.name.assign(name,sizeof name));max.program.count=16;for(size_t i=3;i<16;++i){max.program.phases[i].end=2;max.program.phases[i].stop.timeMs=1000;}for(unsigned i=0;i<8;++i)assert(full.create(full.generation(),max.name,max.program,id)==ProfileResult::Ok);assert(full.encode(c.data(),c.size(),nc)&&nc==ProfileLibrary::MaxImage);assert(recovered.restore(c.data(),nc)&&recovered.count()==8);
    ProfileLibrary apiBank(limits);ProfileSelection selection;ProfileApi api(apiBank,selection,limits,{100,1000000});char reply[10240]{};constexpr VerifiedAccess owner{true,true,true,true,true};auto post=ProfileApiRequest{ApiMethod::Post,"/api/v1/profiles/0","application/json",json};assert(api.handle(post,{true,true,false,false,false},0,reply,sizeof reply).status==403);assert(api.handle(post,owner,1,reply,sizeof reply).status==201);auto get=api.handle({ApiMethod::Get,"/api/v1/profiles/1/1/1",{},{}},owner,2,reply,sizeof reply);assert(get.status==200&&std::string(reply,get.length)==json);assert(apiBank.find(1)->program.adaptive.enabled());const auto* alias=apiBank.find(1);assert(apiBank.replace(1,1,1,alias->name,alias->program)==ProfileResult::Ok&&apiBank.find(1)->program.adaptive.enabled());
    // Program logic remains conventional, including stops and transitions.
    LegacyProgram plain(limits),withMetadata(limits);assert(plain.load(conventional.program)&&withMetadata.load(r.program)&&plain.begin(1000)&&withMetadata.begin(1000));unsigned equal=0;
    for(uint64_t t=1000;t<=31000000;t+=5000){BrewCommand x{},y{};auto s=ProgramSample{5,1.9f,float(t)/1e6f,float(t)/1e6f};assert(plain.step(t,s,x)==withMetadata.step(t,s,y)&&plain.index()==withMetadata.index());assert(x.target==y.target&&x.restriction==y.restriction&&x.phase.pressureMode==y.phase.pressureMode);++equal;}
    for(unsigned i=0;i<1000;++i){AdaptiveProfilePreview preview;assert(preview.begin(r.program,limits,1,2,3,250000));float flow=i%2?1.1f:3.f;unsigned scenario=i%10;
        for(unsigned j=0;j<=10;++j){uint64_t t=10000000+uint64_t(j)*200000;AdaptiveObservation s{1,t,t,2,3,5000+j*200,1,9,flow,true,true,true,true};if(scenario==1)s.calibratedDomain=false;if(scenario==2)s.bypassExcluded=false;if(scenario==3)s.estimatedInflow=j%2?1:3;if(scenario==4)s.fresh=false;if(scenario==5)s.estimatedInflow=5;if(scenario==6)s.outputEstablished=false;if(scenario==7)s.recipeRevision=5;preview.observe(s);}
        auto d=preview.capture(1,2,3,2,scenario==8?6500:7000,12000000);bool learns=scenario==0||scenario==9;assert(d.learned==learns);if(learns){assert(std::fabs(d.target-flow)<.0001f&&d.pressureRestriction==9);auto slew=preview.previewAt(2,100);assert(slew.learned&&std::fabs(slew.target-2)<=.101f);assert(preview.capture(1,2,3,2,7000,12000000).target==d.target);}else if(scenario!=7)assert(d.target==2&&d.pressureRestriction==9);preview.reset();assert(!preview.previewAt(2,100).learned);}
    std::cout<<"1000 v3 JSON round trips, "<<json.size()<<" truncated documents, 12 invalid policies, "<<nb<<" mixed-version cuts, "<<nb*8<<" bit flips, "<<equal<<" identical conventional phase decisions, 1000 adaptive preview cases (coarse/fine, unstable, stale, bypass, no confidence, early stop, slew/reset). Policy="<<sizeof(AdaptiveSpec)<<" B, observer="<<sizeof(AdaptiveProfilePreview)<<" B.\n";
}
static void pattern(){
    Fixture f(100,3,.82);Fit result{};assert(fit(f.train.data(),6,3,f.baseline,1,2,policy,permitted,result));const auto& m=result.model;
    PatternPair pairs[4]{};std::array<std::array<FlowEvidenceWindow,6>,8> windows{};std::array<std::array<uint64_t,120>,8> times{};
    for(size_t i=0;i<8;++i){auto& c=i%2?pairs[i/2].grouped:pairs[i/2].regular;const uint64_t start=m.lastTrainingEnd+1000000+i*10000000;uint64_t total=100;for(size_t j=0;j<6;++j){const uint64_t t=start+(j+1)*1000000;total+=20;windows[i][j]={{t,total,true,100},{.2f,t-1000,true}};for(size_t k=0;k<20;++k)times[i][j*20+k]=start+j*1000000+(i%2?(k/5)*250000+(k%5)*20000+10000:k*50000+10000);}
        c.run={m.lastTrainingId+i+1,0,{start,100,true,100},windows[i].data(),6,i%2?Pattern::Grouped:Pattern::Regular,true,true,true,true};c.activations=times[i].data();c.count=120;Summary s{};assert(replay(c.run,m.baseline,policy,s,&m));c.measurement=measured(s.candidateMl*(i%2?.9:1),false);}
    PatternPreview p{};assert(previewPattern(pairs,m,policy,permitted,1.1,2,p)&&p.accepted&&std::fabs(p.factor-.9)<1e-8);auto wrong=pairs[3].grouped.measurement;pairs[3].grouped.measurement=measured((wrong.gross-wrong.tare)/.9,false);assert(!previewPattern(pairs,m,policy,permitted,1.1,2,p)&&!p.accepted);pairs[3].grouped.measurement=wrong;times[7][1]=times[7][0];assert(!previewPattern(pairs,m,policy,permitted,1.1,2,p));
    std::cout<<"Four matched-pattern pairs (two training, two held out): actual activation cadence, normalized residual correction, independent failure and duplicate event rejection passed. No pattern coefficient applied.\n";
}
static std::string measurementBody(const MeasurementEntry& e){char b[512];const int n=std::snprintf(b,sizeof b,"[\"%llu\",\"%llu\",%u,%u,%.17g,%.17g,%.17g,%.17g,%.17g,%.17g]",static_cast<unsigned long long>(e.session),static_cast<unsigned long long>(e.ticket),unsigned(e.unit),unsigned(e.source),e.gross,e.tare,e.resolution,e.collectionC,e.temperatureUncertaintyC,e.instrumentUncertainty);assert(n>0&&size_t(n)<sizeof b);return {b,size_t(n)};}
static void ui(){
    Fixture f(100,3,.82);Fit result{};assert(fit(f.train.data(),6,3,f.baseline,1,2,policy,permitted,result));auto p=makePlan(result.model,Mode::VerifyExisting);p.existingRevision=1;WizardCaptureService service;WizardServiceMailbox box;WizardUiBridge bridge(service,box,1000);WizardUiApi api;constexpr VerifiedAccess owner{true,true,true,true,true};char out[4096];ProfileApiRequest get{ApiMethod::Get,"/api/v1/calibration",{},{}},post{ApiMethod::Post,"/api/v1/calibration/measurement","application/json",{}};
    assert(api.handle(get,owner,0,out,sizeof out).status==200&&std::string(out).find("false")!=std::string::npos);api.bind(&bridge);assert(service.begin(1,p,policy,f.baseline,0,nullptr,nullptr,0,permitted));
    VerifyFixture e(result.model,0,.82);auto s=snap(e.run,StageKind::Verification,1,p.stages(),0,1,SequenceState::AwaitReady);assert(service.prepare(s,e.plan,e.run.initial.timeUs-1,permitted));s.state=SequenceState::AwaitPrediction;ServiceReceipt receipt{};assert(service.freeze(s,e.run,s.record.end,permitted,receipt));s.state=SequenceState::AwaitMeasurement;auto m=entry(s,measured(e.old,false));const auto body=measurementBody(m);post.body=body;const auto now=s.record.end+1;assert(bridge.publish(s,nullptr,provenance,permitted,now));assert(api.handle(get,owner,now,out,sizeof out).status==200&&std::string(out).find("\"actual_ml\":null")!=std::string::npos&&std::string(out).find("\"can_measure\":true")!=std::string::npos);
    for(unsigned mask=0;mask<31;++mask){VerifiedAccess denied{bool(mask&1),bool(mask&2),bool(mask&4),bool(mask&8),bool(mask&16)};assert(api.handle(post,denied,now,out,sizeof out).status>=400);}
    for(size_t n=0;n<body.size();++n){post.body=std::string_view(body).substr(0,n);assert(api.handle(post,owner,now,out,sizeof out).status==400);}post.body=body;assert(api.handle(post,owner,now+1001,out,sizeof out).status==503);assert(api.handle(post,owner,now,out,8).status==507);assert(api.handle(post,owner,now,out,sizeof out).status==202);assert(api.handle(post,owner,now,out,sizeof out).status==409);assert(api.handle(get,owner,now,out,sizeof out).status==200&&std::string(out).find("\"actual_ml\":null")==std::string::npos&&std::string(out).find("\"can_measure\":false")!=std::string::npos);api.bind(nullptr);assert(api.handle(post,owner,now,out,sizeof out).status==503);
    std::cout<<"Wizard measurement API: frozen prediction before measurement, 31 denied access combinations, "<<body.size()<<" truncated inputs, stale/duplicate/buffer/detachment rejection passed. No actuator route.\n";
}
// Full counted-volume path using independently synthesized physical receipts.
// No actuator port or fake local grant is linked into the device firmware.
static void guidedVolume(){
    constexpr LocalGuards guards{true,true,true,true,true,true,true,true,true,true,true};
    unsigned training=0,verified=0;
    for(unsigned edge:{50u,60u,100u,120u})for(bool bad:{false,true}){
        const PumpCalibration b{edge>60?edge/2:edge,.27f,-.2f,12.f};
        SequencePlan p{};p.mode=Mode::GuidedVolume;p.prime={25,10,12,2000000};p.demands={20,40,50,0,0};p.edgeRate=edge;p.baselineRevision=1;
        p.settleUs=200000;p.waitUs=10000000;p.maxSessionUs=900000000;p.verificationHardClicks=400;
        for(size_t i=0;i<3;++i){
            p.volumeTraining[i]={20,0,400,30000000};
            auto& h=p.holdouts[i];h.id=101+i;h.hardClicks=400;h.maxUs=30000000;
        }
        assert(configureGuidedVolumes(p,b,policy,.2f));
        for(auto& l:p.volumeTraining)l.hardClicks=l.targetClicks+1;
        auto invalid=p;invalid.volumeTraining[1].targetClicks=invalid.volumeTraining[0].targetClicks;assert(!invalid.valid(policy));
        invalid=p;invalid.holdouts[1].knot=0;assert(!invalid.valid(policy));
        assert(p.valid(policy)&&p.trainingCount()==9&&p.stages()==13);
        std::array<FlowEvidenceWindow,512> pool{};PumpWizardSequence sequence;WizardCaptureService service;WizardRuntimeHandoff join;ServiceReceipt receipt{};uint64_t now=1000,total=0;
        PumpCalibrationRegistry registry(b,1,edge,policy);PumpCalibrationJournal journal;Slots slots;assert(journal.boot(slots,registry,bootPermit)==R::Empty);
        assert(sequence.begin(p,policy,b,1,now,guards));assert(service.begin(1,p,policy,b,2,nullptr,pool.data(),pool.size(),permitted));
        auto count=[&]{return CountSnapshot{now,total,true,edge};};
        auto tick=[&](uint64_t dt,uint64_t clicks){now+=dt;total+=clicks;assert(sequence.tick(now,count(),guards));};
        auto acknowledge=[&]{WizardServiceMailbox box;assert(box.submit(receipt));assert(box.consume(sequence,++now,guards)==receipt.accepted);};
        for(size_t i=0;i<p.stages();++i){
            auto s=sequence.snapshot();assert(s.state==SequenceState::AwaitReady&&s.index==i&&s.shadowDemand==0);
            assert(!registry.stage(0,service,review)&&slots.writes==0&&registry.observationRevision()==1);
            const unsigned rate=std::array<unsigned,3>{10,20,25}[s.knot];
            if(s.kind==StageKind::Verification){
                assert(s.expectedMl==30&&s.revision==2&&!s.targetClicks);
                assert(!sequence.authorize(1,s.ticket,true,now,count(),guards));
                assert(join.offer(sequence)&&join.prepare(service,now,permitted));
                assert(!join.authorize(sequence,1,s.ticket,false,now,count(),guards));
                const auto clicks=sequence.snapshot().targetClicks;
                assert(clicks>uint64_t(std::round(30/perClick(.2,b.mainsHz)))&&clicks==service.preparedClicks());
                assert(!sequence.prepareVolume(1,s.ticket,1,clicks));
                assert(!sequence.prepareVolume(1,s.ticket,2,clicks+1));
            }
            assert(join.authorize(sequence,1,s.ticket,true,now,count(),guards));s=sequence.snapshot();
            const auto target=s.targetClicks;assert(target);auto initial=count();
            std::array<FlowEvidenceWindow,64> windows{};WizardStageRecorder recorder;
            if(s.kind==StageKind::Prime){tick(1000000,target);tick(p.settleUs,0);continue;}
            if(s.kind==StageKind::Training)assert(s.knot==(i-1)/3&&s.expectedMl==p.expectedMl[(i-1)%3]&&target==p.volumeTraining[(i-1)%3].targetClicks);
            assert(recorder.begin(s,initial,policy,guards,permitted,true,windows.data(),windows.size()));
            uint64_t left=target;double actual=0;
            while(left){const auto n=std::min<uint64_t>(left,rate);tick(n*1000000/rate,n);left-=n;
                assert(recorder.append(count(),{.2f,now-1000,true},guards,permitted,true));actual+=n*perClick(.2,b.mainsHz)*trueFactor(rate,.82);
            }
            assert(sequence.snapshot().state==SequenceState::Settling&&!sequence.snapshot().shadowDemand);
            assert(recorder.seal(sequence.snapshot(),guards,permitted,true));tick(p.settleUs,0);s=sequence.snapshot();
            const Run* run=recorder.run(s.session,s.ticket);assert(run&&stageMatchesRun(s.record,*run));
            if(s.kind==StageKind::Training){
                assert(service.training(s,*run,entry(s,measured(actual,i%2)),provenance,permitted,receipt));acknowledge();++training;
                if(i==p.trainingCount()){assert(service.fitCandidate(sequence.snapshot(),permitted,receipt));acknowledge();assert(service.fitReport().model.revision==2);}
            }else{
                assert(service.freeze(s,*run,now,permitted,receipt));acknowledge();s=sequence.snapshot();
                auto prediction=service.verification(i-1-p.trainingCount())->prediction();assert(std::fabs(prediction.summary.candidateMl-30)<.2&&std::fabs(prediction.summary.legacyMl-30)>3);
                assert(service.measure(s,entry(s,measured(bad&&i==p.stages()-1?actual*1.2:actual,i%2)),provenance,++now,permitted,receipt));acknowledge();++verified;
            }
        }
        assert(service.review(sequence.snapshot(),receipt)&&receipt.accepted==!bad);acknowledge();
        assert(slots.writes==0&&registry.observationRevision()==1);
        assert(registry.stage(0,service,review)==!bad);
        if(!bad){assert(registry.changeDurably(journal,slots,CalibrationChange::Approve,0,2,review,storePermit())==R::Ok&&registry.observationRevision()==2&&slots.writes==1);
            PumpCalibrationRegistry reload(b,1,edge,policy);PumpCalibrationJournal reader;assert(reader.boot(slots,reload,bootPermit)==R::Ok&&reload.observationRevision()==2);}
        else assert(!slots.writes&&registry.observationRevision()==1);
    }
    std::cout<<"Guided volume: "<<training<<" varied-count training runs, "<<verified<<" candidate-calculated 30 mL checks, four durable commits and reloads, four failed verifications retaining old calibration; all four edge-rate paths.\n";
}
// Two-measurement sessions, first from factory then from a saved curve.
// The second verification is deliberately imperfect, but significantly
// better than the saved model on the very same independent evidence.
static void quickVolume(){
    constexpr LocalGuards guards{true,true,true,true,true,true,true,true,true,true,true};
    for(unsigned edge:{50u,60u,100u,120u}){
        const PumpCalibration b{edge>60?edge/2:edge,.27f,-.2f,12.f};
        PumpCalibrationRegistry registry(b,1,edge,policy);PumpCalibrationJournal journal;Slots slots;assert(journal.boot(slots,registry,bootPermit)==R::Empty);
        for(unsigned attempt=0;attempt<3;++attempt){
            const auto generation=registry.generation();const auto savedRevision=registry.observationRevision();const auto* prior=registry.observationModel();const uint32_t revision=registry.highestRevision()+1;
            SequencePlan p{};p.mode=Mode::QuickVolume;p.prime={25,10,12,2000000};p.demands[0]=40;p.training={40,0,500,30000000};p.edgeRate=edge;p.baselineRevision=1;p.existingRevision=savedRevision;
            p.settleUs=200000;p.waitUs=10000000;p.maxSessionUs=900000000;p.verificationHardClicks=500;p.holdouts[0].id=101;p.holdouts[0].hardClicks=500;p.holdouts[0].maxUs=30000000;
            assert(configureQuickVolume(p,b,prior,policy,.2f)&&p.stages()==3&&p.trainingCount()==1&&p.verificationCount()==1);
            auto wrong=p;wrong.existingRevision=999;assert(!configureQuickVolume(wrong,b,prior,policy,.2f));
            std::array<FlowEvidenceWindow,64> pool{};PumpWizardSequence sequence;WizardCaptureService service;WizardRuntimeHandoff join;ServiceReceipt receipt{};uint64_t now=1000,total=0;
            assert(sequence.begin(p,policy,b,1,now,guards)&&service.begin(1,p,policy,b,revision,prior,pool.data(),pool.size(),permitted));
            auto count=[&]{return CountSnapshot{now,total,true,edge};};
            auto tick=[&](uint64_t dt,uint64_t clicks){now+=dt;total+=clicks;assert(sequence.tick(now,count(),guards));};
            auto ack=[&]{WizardServiceMailbox box;assert(box.submit(receipt));assert(box.consume(sequence,++now,guards)==receipt.accepted);};
            const double factor=attempt==0?.82:attempt==1?.96:.82; // third fit deliberately wrong
            for(size_t i=0;i<p.stages();++i){
                auto s=sequence.snapshot();assert(s.index==i&&s.state==SequenceState::AwaitReady&&!s.shadowDemand);
                assert(!registry.stage(generation,service,review)&&slots.writes==generation);
                if(i==2){assert(s.expectedMl==30&&join.offer(sequence)&&join.prepare(service,now,permitted));assert(!join.authorize(sequence,1,s.ticket,false,now,count(),guards));}
                assert(join.authorize(sequence,1,s.ticket,true,now,count(),guards));s=sequence.snapshot();auto initial=count();const auto target=s.targetClicks;
                if(i==0){tick(1000000,target);tick(p.settleUs,0);continue;}
                if(i==1)assert(s.expectedMl==60);
                std::array<FlowEvidenceWindow,64> windows{};WizardStageRecorder recorder;assert(recorder.begin(s,initial,policy,guards,permitted,true,windows.data(),windows.size()));
                uint64_t left=target;double factoryMl=0;while(left){const auto n=std::min<uint64_t>(left,20);tick(n*50000,n);left-=n;assert(recorder.append(count(),{.2f,now-1000,true},guards,permitted,true));factoryMl+=n*perClick(.2,b.mainsHz);}
                assert(recorder.seal(sequence.snapshot(),guards,permitted,true));tick(p.settleUs,0);s=sequence.snapshot();const auto* run=recorder.run(s.session,s.ticket);assert(run);
                if(i==1){assert(service.training(s,*run,entry(s,measured(factoryMl*factor,edge>60)),provenance,permitted,receipt));ack();assert(service.fitCandidate(sequence.snapshot(),permitted,receipt));ack();const auto& fitted=service.fitReport().model;assert(std::fabs(fitted.knots[1].factor-factor)<.00001);if(prior){assert(fitted.count==prior->count&&fitted.knots[0].rate==prior->knots[0].rate&&fitted.lowPressure==prior->lowPressure);}}
                else{
                    assert(service.freeze(s,*run,now,permitted,receipt));ack();s=sequence.snapshot();const auto* v=service.verification(0);assert(v&&std::fabs(v->prediction().summary.candidateMl-30)<.2&&v->previousRevision()==savedRevision);
                    const double actual=attempt==0?factoryMl*factor:attempt==1?factoryMl*factor*.966:v->previousMl();
                    assert(service.measure(s,entry(s,measured(actual,edge<=60)),provenance,++now,permitted,receipt));ack();v=service.verification(0);assert(v->review().accepted==(attempt!=2));if(attempt==1){assert(!v->review().recommended&&v->review().upperRelative>policy.maxMeanError);assert(std::fabs(v->previousMl()-factoryMl*.82)<.001);}
                }
            }
            assert(service.review(sequence.snapshot(),receipt)&&receipt.accepted==(attempt!=2));ack();assert(slots.writes==generation&&registry.observationRevision()==savedRevision);
            assert(registry.stage(generation,service,review)==(attempt!=2));if(attempt!=2){assert(registry.changeDurably(journal,slots,CalibrationChange::Approve,generation,revision,review,storePermit())==R::Ok);PumpCalibrationRegistry reload(b,1,edge,policy);PumpCalibrationJournal reader;assert(reader.boot(slots,reload,bootPermit)==R::Ok&&reload.observationRevision()==revision);}
            else assert(registry.observationRevision()==savedRevision&&slots.writes==generation);
        }
    }
    std::cout<<"Quick volume: 12 two-measurement sessions, 4 imperfect but improved saves, 4 rejected regressions; four event paths, saved-model comparison and journal reload.\n";
}
// New local maintenance adapter through the authenticated measurement API.
// Synthetic host evidence ONLY. No board output grants are exercised.
static void maintenanceOwner(){
    constexpr LocalGuards guards{true,true,true,true,true,true,true,true,true,true,true};
    constexpr VerifiedAccess owner{true,true,true,true,true};
    for(unsigned edge:{50u,60u,100u,120u})for(bool advanced:{false,true}){
        const PumpCalibration b{edge>60?edge/2:edge,.27f,-.2f,12.f};
        PumpCalibrationRegistry registry(b,1,edge,policy);PumpCalibrationJournal journal;Slots slots;assert(journal.boot(slots,registry,bootPermit)==R::Empty);
        for(unsigned attempt=0;attempt<(advanced?2u:4u);++attempt){
            SequencePlan p{};p.mode=Mode::QuickVolume;p.prime={25,10,12,2000000};p.demands[0]=40;p.training={40,0,500,30000000};p.edgeRate=edge;p.baselineRevision=1;p.existingRevision=registry.observationRevision();p.settleUs=200000;p.waitUs=10000000;p.maxSessionUs=900000000;p.verificationHardClicks=500;p.holdouts[0].id=101;p.holdouts[0].hardClicks=500;p.holdouts[0].maxUs=30000000;
            if(advanced){
                p.mode=Mode::GuidedVolume;p.demands={20,40,50,0,0};
                for(size_t k=0;k<3;++k){p.volumeTraining[k]={20,0,400,30000000};p.holdouts[k].id=101+k;p.holdouts[k].hardClicks=400;p.holdouts[k].maxUs=30000000;}
                assert(configureGuidedVolumes(p,b,policy,.2f));
            }else assert(configureQuickVolume(p,b,registry.observationModel(),policy,.2f));
            std::array<FlowEvidenceWindow,512> training{};std::array<FlowEvidenceWindow,64> stage{};WizardUiApi api;PumpMaintenanceSession session(api);uint64_t now=1000,total=0;const auto generation=registry.generation();
            auto count=[&]{return CountSnapshot{now,total,true,edge};};
            auto start=[&](const LocalGuards& g,FlowEvidenceWindow* output){return session.begin(1,p,policy,b,registry,training.data(),training.size(),output,stage.size(),count(),g,permitted,true);};
            auto unsafe=guards;unsafe.heaterInhibited=false;assert(!start(unsafe,stage.data()));assert(!start(guards,training.data()));assert(start(guards,stage.data()));
            auto poll=[&]{++now;assert(session.service(now,true,guards,permitted,true,provenance));};
            auto tick=[&](uint64_t dt,uint64_t clicks){now+=dt;total+=clicks;assert(session.tick(count(),{.2f,now-1000,true},guards,permitted,true));};
            auto save=[&](const ReviewPermit& approval){return session.save(registry,journal,slots,guards,permitted,true,approval,storePermit());};
            auto read=[&](char* out){return api.handle({ApiMethod::Get,"/api/v1/calibration",{},{}},owner,now,out,4096).status;};
            const double factor=attempt==0?.82:attempt==1?.96:.82;
            for(size_t i=0;i<p.stages();++i){
                auto s=session.snapshot();assert(s.state==SequenceState::AwaitReady&&s.index==i);assert(save(review)==R::Busy&&slots.writes==generation);
                poll();assert(!session.authorize(1,s.ticket,false,count(),guards,permitted,true));assert(!session.authorize(1,s.ticket+1,true,count(),guards,permitted,true));
                assert(session.authorize(1,s.ticket,true,count(),guards,permitted,true));s=session.snapshot();assert(s.shadowDemand);
                assert(!session.service(now,false,guards,permitted,true,provenance));
                if(attempt==3){unsafe=guards;unsafe.switchesReleased=false;assert(!session.tick(count(),{.2f,now,true},unsafe,permitted,true));assert(!session.snapshot().shadowDemand);break;}
                uint64_t left=s.targetClicks;double factoryMl=0;
                if(i==0){tick(1000000,left);tick(p.settleUs,0);continue;}
                const unsigned rate=advanced?std::array<unsigned,3>{10,20,25}[s.knot]:20;
                while(left){auto n=std::min<uint64_t>(left,rate);tick(n*1000000/rate,n);left-=n;factoryMl+=n*perClick(.2,b.mainsHz);}
                assert(!session.snapshot().shadowDemand);tick(p.settleUs,0);
                if(s.kind==StageKind::Verification){assert(session.snapshot().state==SequenceState::AwaitPrediction);poll();}
                poll();s=session.snapshot();assert(s.state==SequenceState::AwaitMeasurement);char out[4096],body[512];assert(read(out)==200&&std::strstr(out,"\"can_measure\":true"));
                const double actual=advanced?factoryMl*trueFactor(rate,.82)*(attempt==1&&i==p.stages()-1?1.2:1.):s.kind==StageKind::Training?factoryMl*factor:attempt==0?factoryMl*factor:attempt==1?factoryMl*factor*.966:factoryMl*.96;
                const auto m=entry(s,measured(actual,edge>60));const int n=std::snprintf(body,sizeof body,"[\"%llu\",\"%llu\",%u,%u,%.17g,%.17g,%.17g,%.17g,%.17g,%.17g]",static_cast<unsigned long long>(m.session),static_cast<unsigned long long>(m.ticket),unsigned(m.unit),unsigned(m.source),m.gross,m.tare,m.resolution,m.collectionC,m.temperatureUncertaintyC,m.instrumentUncertainty);
                assert(n>0&&size_t(n)<sizeof body);ProfileApiRequest req{ApiMethod::Post,"/api/v1/calibration/measurement","application/json",{body,size_t(n)}};assert(api.handle(req,{true,true,false,false,false},now,out,sizeof out).status==403);assert(api.handle(req,owner,now,out,sizeof out).status==202);assert(api.handle(req,owner,now,out,sizeof out).status==409);poll();poll();
            }
            char out[4096];
            if(attempt==3){assert(read(out)==200&&std::strstr(out,"\"available\":false"));assert(save(review)==R::Busy&&slots.writes==generation);continue;}
            poll();assert(read(out)==200&&std::strstr(out,"\"actual_ml\":"));
            if((advanced&&attempt==1)||(!advanced&&attempt==2)){assert(session.rejected()&&session.snapshot().state==SequenceState::Failed&&std::strstr(out,"\"accepted\":false"));assert(save(review)==R::Busy&&slots.writes==generation);session.cancel();continue;}
            assert(session.snapshot().state==SequenceState::PreviewDone&&std::strstr(out,"\"review_accepted\":true"));auto denied=review;denied.localApproval=false;assert(save(denied)==R::Busy&&slots.writes==generation);assert(save(review)==R::Ok&&slots.writes==generation+1);assert(read(out)==200&&std::strstr(out,"\"available\":false"));
            PumpCalibrationRegistry reload(b,1,edge,policy);PumpCalibrationJournal reader;assert(reader.boot(slots,reload,bootPermit)==R::Ok&&reload.observationRevision()==registry.observationRevision());
        }
    }
    std::cout<<"Maintenance adapter: 24 host sessions (16 Quick, 8 Advanced) through local authorization, exact capture, authenticated measurement, review, journal commit/reload, rejected review and switch cancellation.\n";
}
int main(int argc,char** argv){assert(argc==2);registry(argv[1]);guidedVolume();quickVolume();maintenanceOwner();adaptive();pattern();ui();return 0;}
