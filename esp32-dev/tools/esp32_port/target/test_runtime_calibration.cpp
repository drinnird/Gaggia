#include "../sdk_probe/src/runtime_calibration_service.h"
#include "ProfileSlotIo.h"
#include <cassert>
#include <iostream>
#include <string>
using namespace gaggia::target;
using Step=RuntimeCalibrationService::Step;
constexpr VerifiedAccess auth{true,true,true,true,true};
constexpr BootStoragePermit bootPermit{true,true,true};
const RuntimeCalibrationPolicy policies{{6,.2,100,125,.06,32},{50,.2,3.8,4.2,.3,5},true,true};
const PumpCalibration baseline{60,.27f,-.2f,9.f};
const DeliveryBootReview review{{{1,1000,2,.01,.0001},100000,25000,40,2,.08},{{true,true,true},true,true},true,true};
const DeliveryBootInput input{review};
const char* boot="1234567812345678";
struct Harness {
    RuntimeCalibrationService svc;LiveDeliveryCapture capture;uint64_t now=1000000;uint32_t revision=1;LiveTelemetry live{};char out[4096]{};
    Harness(){assert(svc.configure(policies,baseline,input));live.committed=true;live.switchesReleased=true;live.view.mode=MachineMode::Idle;}
    ProfileApiReply send(const char* action,std::string arg={},VerifiedAccess access=auth,bool storage=true,bool validRevision=true){
        std::string path=std::string("/api/v1/calibration/runtime/")+action,body=std::string(boot)+" "+std::to_string(validRevision?revision:revision-1)+(arg.empty()?"":" "+arg);live.captured=now;
        auto r=svc.handle({ApiMethod::Post,path,"application/octet-stream",body},access,now,live,storage,capture,boot,out,sizeof out);if(r.status==200)++revision;return r;
    }
    void get(){live.captured=now;assert(svc.handle({ApiMethod::Get,"/api/v1/calibration/runtime",{},{}},auth,now,live,true,capture,boot,out,sizeof out).status==200);}
    void finish(bool ok){svc.finish(ok);++revision;get();}
    void has(const char* text){assert(std::strstr(out,text));}
};
MaintenanceStoragePermit storage(){MachineView v{};v.mode=MachineMode::Storage;return {true,true,true,v};}
SensorDiagnostic sample(RawSensorKind k,int code,uint64_t seq,uint64_t time){
    const uint32_t word=k==RawSensorKind::Pressure1015?(uint32_t(code)&0xfff)<<4:(uint32_t(code)&0x3fff)<<18;
    int actual=0;float legacy=0;assert(sensorCode(k,word,actual,legacy)&&actual==code);
    const gaggia::control::Sample s{legacy,time,true};return {{seq,s},{k,word,s}};
}
void sensor(Harness& h,ProfileSlotIo& io,bool pressure,bool reject=false){
    const auto kind=pressure?RawSensorKind::Pressure1015:RawSensorKind::Temperature31855;
    assert(h.send("start",pressure?"pressure":"temperature").status==200);
    assert(h.send("save").status==409);
    uint64_t sequence=1;
    for(unsigned i=0;i<3;++i){
        h.now+=2000000;const int ref=pressure?int(i*5):25+35*int(i),code=pressure?175+110*ref:4*ref-3;
        assert(h.send("point",std::to_string(ref)).status==200&&h.svc.pending());
        auto raw=sample(kind,code,sequence++,h.now);auto latest=raw.publication;latest.sample.value+=.25f;
        assert(h.svc.step(h.now,storage(),latest,raw,io)==Step::Waiting);
        // Corrected controller value need not equal raw legacy value. The
        // original sequence/time must still match the raw acquisition.
        assert(h.svc.step(h.now,storage(),latest,raw,io)==Step::Waiting);
        for(unsigned j=0;j<16;++j){h.now+=pressure?20000:70000;raw=sample(kind,code+(reject&&i==1?10:0),sequence++,h.now);latest=raw.publication;latest.sample.value+=.25f;
            assert(h.svc.step(h.now,storage(),latest,raw,io)==(j==15?Step::Ok:Step::Waiting));}
        h.finish(true);h.has("\"state\":\"references\"");
    }
    assert(h.send("fit").status==200);h.has(reject?"\"accepted\":false":"\"accepted\":true");
    if(reject){assert(h.send("save").status==409);return;}
    assert(h.send("save").status==200);assert(h.svc.step(h.now,{}, {},{},io)==Step::Failed);assert(h.svc.step(h.now,storage(),{},{},io)==Step::Ok);h.finish(true);h.has("\"state\":\"saved\"");h.has("\"applied\":false");
    assert(h.send("start","pump").status==409);SensorCalibrationNvs nvs;SensorCalibrationCoefficients c{};assert(nvs.coefficients(kind,c));
    if(pressure){assert(c.slope==110&&c.zero==175);}else assert(c.offset==.75);
}
struct PumpFixture {
    static constexpr size_t N=80;std::array<std::array<FlowEvidenceWindow,N>,6> raw{};std::array<FlowEvidenceRun,6> runs{};
    PumpFixture(float truth){for(size_t i=0;i<6;++i){uint64_t t=1000000+i*5000000,clicks=1000;const unsigned rate=i%2?120:100;PumpCalibration model=baseline;model.zeroFlowPerClick=truth;PumpRegulation pump(model);assert(pump.bindDetectedRate(rate));double ref=0;auto& r=runs[i];r={i+1,{t,clicks,true,rate},raw[i].data(),N,t,0,0};for(size_t j=0;j<N;++j){t+=50000;const float bar=float(1+3*(i%3))+.02f*float(j%4);const unsigned n=1+unsigned(j%2);clicks+=n;raw[i][j]={{t,clicks,true,rate},{bar,t-1000,true}};ref+=double(float(n)*pump.perClick(bar).value);}r.referenceEnd=t;r.referenceMl=ref;}}
    void record(LiveDeliveryCapture& c,size_t i){const auto& r=runs[i];LiveTelemetry live{};live.committed=live.shotRunning=true;live.shotId=r.id;live.view.mode=MachineMode::Brew;live.pressureAge=30000;live.captured=r.initial.timeUs;live.deliveryCount=r.initial;live.pressure={raw[i][0].pressure.value,r.initial.timeUs-1000,true};assert(c.begin(live.captured,live));for(size_t j=0;j<N;++j){const auto& w=raw[i][j];live.captured=w.count.timeUs;live.deliveryCount=w.count;live.pressure=w.pressure;if(j+1<N)c.observe(live.captured,live);else assert(c.finish(live.captured,live));}}
};
int main(int argc,char** argv){assert(argc==2);std::string a=std::string(argv[1])+"/runtime-delivery-a",b=std::string(argv[1])+"/runtime-delivery-b";ProfileSlotIo io(a.c_str(),b.c_str());
    {RuntimeCalibrationService denied;LiveDeliveryCapture c;LiveTelemetry l{};char text[4096]{};assert(denied.handle({ApiMethod::Post,"/api/v1/calibration/runtime/start","application/octet-stream","1234567812345678 1 pressure"},auth,1,l,true,c,boot,text,sizeof text).status==409);}
    {Harness h;assert(h.send("start","pressure",{}).status==401);assert(h.send("start","pressure",{true,true,true,true,false}).status==403);assert(h.send("start","pressure",auth,true,false).status==409);assert(h.send("start","pressure",auth,false).status==409);h.live.switchesReleased=false;assert(h.send("start","pressure").status==409);h.live.switchesReleased=true;sensor(h,io,true);}
    {Harness h;sensor(h,io,false);}
    {Harness h;sensor(h,io,true,true);}
    {Harness h;assert(h.send("start","pressure").status==200);assert(h.send("point","0").status==200);h.now+=10000001;assert(h.svc.expired(h.now));h.finish(false);h.has("\"state\":\"capture_failed\"");h.has("\"count\":0");}
    // Independent candidate fixture, exact equivalence with original raw
    // replay for every accepted run. Journal seeded as a commissioned boot.
    PumpFixture seed(.27f),f(.285f);DeliveryCalibrationJournal journal;assert(journal.boot(io,baseline,review,bootPermit)==JournalResult::Empty);DeliveryPreview seedFit{};assert(journal.fitAndCommit(io,seed.runs.data(),6,review,bootPermit,seedFit)==JournalResult::Ok);
    RuntimeDeliveryEvidence compact;LiveDeliveryCapture c;for(size_t i=0;i<6;++i){f.record(c,i);assert(compact.add(c,c.token(),f.runs[i].referenceMl,baseline,review.policy));assert(!compact.add(c,c.token(),f.runs[i].referenceMl,baseline,review.policy));assert(c.release(c.token())&&!c.hasWorkspace());}
    const auto expected=previewFlowDelivery(f.runs.data(),6,baseline,review.policy,review.evidencePermit),actual=compact.fit(baseline,review);
    assert(expected.status==DeliveryStatus::AcceptedPreview&&actual.status==expected.status&&actual.candidate==expected.candidate&&actual.candidateHoldoutRmse==expected.candidateHoldoutRmse);for(size_t i=0;i<6;++i)assert(actual.candidateError[i]==expected.candidateError[i]);compact.clear();
    {Harness h;assert(h.send("start","pump").status==200);for(size_t i=0;i<6;++i){f.record(h.capture,i);h.now=f.runs[i].referenceEnd+1;assert(h.send("add",std::to_string(h.capture.token())+" "+std::to_string(f.runs[i].referenceMl)).status==200);assert(!h.capture.hasWorkspace());}assert(h.send("fit").status==200);h.has("\"accepted\":true");assert(h.send("save").status==200);assert(h.svc.step(h.now,storage(),{},{},io)==Step::Ok);h.finish(true);h.has("\"state\":\"saved\"");auto restored=baseline;DeliveryPreview p{};assert(restoreDeliveryCalibration(io,restored,input,bootPermit,p)==JournalResult::Ok);assert(std::fabs(restored.zeroFlowPerClick-.285f)<.000001);}
    std::cout<<"PASS: native sensor and pump API, auth/revision/idle/permit rejection, distinct raw receipt capture, middle-point rejection, compact replay exact match, durable sensor records and pump reboot restore. Host fixtures only. sizeof capture window="<<sizeof(FlowEvidenceWindow)<<", runtime service="<<sizeof(RuntimeCalibrationService)<<".\n";
}
