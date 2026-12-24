#pragma once
// Service-owned runtime recalibration. Pressure tare transfers a verified
// coefficient to its acquisition owner only within the output-off Storage window.
#include "../../target/RuntimeCalibration.h"
#include "../../target/StopPreferenceService.h"
#include "sensor_calibration_nvs.h"
namespace gaggia::target {
class RuntimeCalibrationService {
public:
    enum class Kind:uint8_t {None,Pressure,Temperature,Pump};
    enum class Work:uint8_t {None,Point,Save,Undo};
    void bindPressureUpdate(PressureLiveUpdate& handoff){if(!configured_)liveUpdate_=&handoff;}
    // Call before releasing the controller storage window on failure.
    void abortLiveIfUnconfirmed(){if(tare_&&writeAttempted_&&liveUpdate_)liveUpdate_->fail();}
    bool configure(const RuntimeCalibrationPolicy& policy,const PumpCalibration& base,const DeliveryBootInput& input){
        if(configured_||(!policy.valid()&&!input.allowFactoryBaseline)||(policy.pump&&(!base.valid()||!input.review.allowed()||input.useLocalImport)))return false;
        policy_=policy;base_=base;allowFactory_=input.allowFactoryBaseline;review_=input.review;review_.requireUsableDomain=true;
        factoryTare_=allowFactory_&&!policy_.pressure.valid();
        if(factoryTare_&&!liveUpdate_)return false;
        configured_=true;return true;
    }
    bool enabled()const{return configured_&&(policy_.valid()||factoryTare_);}
    void discardBeforeLaunch(){configured_=false;factoryTare_=false;policy_={};liveUpdate_=nullptr;}
    bool pending()const{return work_!=Work::None;}
    bool captureExclusive()const{return pending();}
    bool tarePending()const{return pending()&&tare_;}
    uint64_t pressureAppliedAt()const{return tare_&&writeAttempted_?ackTime_:0;}
    static bool coldPressure(uint64_t now,const LiveTelemetry& live){return displaySample(now,live.temperature,live.tempAge)&&live.temperature.value<=45&&displaySample(now,live.pressure,live.pressureAge)&&std::fabs(live.pressure.value)<=.5f;}
    static bool startupTare(uint64_t now,const LiveTelemetry& live){return live.committed&&displayFresh(now,live)&&live.switchesReleased&&live.view.mode==MachineMode::Startup&&live.view.startupAwaitingFill&&live.view.fault==MachineFault::None&&live.view.rinse==RinseState::Disarmed&&coldPressure(now,live);}
    // No waiting indefinitely for an idle machine or an unavailable handoff.
    bool expired(uint64_t now)const{return pending()&&(now<requested_||now-requested_>10000000);}
    static bool idle(uint64_t now,const LiveTelemetry& live){return live.committed&&displayFresh(now,live)&&live.switchesReleased&&live.view.mode==MachineMode::Idle&&live.view.fault==MachineFault::None&&live.view.rinse==RinseState::Disarmed;}
    bool handles(std::string_view p)const{return p==Path||p.substr(0,Path.size()+1)=="/api/v1/calibration/runtime/";}
    ProfileApiReply handle(const ProfileApiRequest& req,const VerifiedAccess& a,uint64_t now,const LiveTelemetry& live,bool storageIdle,LiveDeliveryCapture& capture,const char* boot,char* out,size_t cap){
        if(!a.authenticated)return {401,0};
        if(!a.read)return {403,0};
        if(!out||cap<2048)return {507,0};
        if(req.method==ApiMethod::Get){if(req.path!=Path||!req.body.empty())return {400,0};return snapshot(boot,now,live,out,cap);}
        if(req.method!=ApiMethod::Post)return {405,0};
        if(!a.write||!a.sameOrigin||!a.csrf)return {403,0};
        if(req.contentType!="application/octet-stream")return {415,0};
        if(!enabled()||!storageIdle||pending()||revision_==UINT32_MAX)return {409,0};
        auto body=req.body;const auto nonce=part(body);uint32_t rev=0;
        if(nonce!=boot||!decimalPreference(part(body),rev)||rev!=revision_)return {409,0};
        const auto action=req.path.substr(Path.size());
        if(action=="/done"&&body.empty()&&saved_&&tare_&&applied_){clear(capture);saved_=false;applied_=false;undoAvailable_=false;state_="idle";}
        else if(action=="/undo"&&body.empty()&&saved_&&tare_&&applied_&&undoAvailable_){
            if(!tareReady(now,live))return {409,0};
            work_=Work::Undo;requested_=now;state_="saving";undoAvailable_=false;
        }else if(saved_)return {409,0};
        else if(action=="/cancel"&&body.empty()){
            if(capture.state()==LiveDeliveryCapture::State::Recording)return {409,0};
            clear(capture);state_="idle";
        }else{
            if(!idle(now,live)&&!((tare_||(action=="/start"&&body=="tare"))&&startupTare(now,live)))return {409,0};
            if(action=="/start"){
                const auto k=(body=="pressure"||body=="tare")?Kind::Pressure:body=="temperature"?Kind::Temperature:body=="pump"?Kind::Pump:Kind::None;
                if(!available(k)||(factoryTare_&&body=="pressure")||capture.state()==LiveDeliveryCapture::State::Recording||(liveUpdate_&&body=="pressure")||(body=="tare"&&(!liveUpdate_||liveUpdate_->failed())))return {409,0};
                const bool tare=body=="tare";
                clear(capture);tare_=tare;kind_=k;state_="references";if(k!=Kind::Pump)sensor_.reset(rawKind());
            }else if(action=="/point"){
                double ref=0;if(kind_==Kind::None||kind_==Kind::Pump||sensor_.count()>=(tare_?1u:3u)||!calibrationDecimal(body,ref)||(tare_&&(ref!=0||!tareReady(now,live)))||(sensor_.count()&&ref<=sensor_.point(sensor_.count()-1).reference))return {400,0};
                reference_=ref;fit_={};work_=Work::Point;requested_=now;started_=false;state_="queued";
            }else if(action=="/add"){
                uint32_t token=0;double ref=0;
                if(kind_!=Kind::Pump||!decimalPreference(part(body),token)||!calibrationDecimal(body,ref)||!delivery_.add(capture,token,ref,base_,review_.policy))return {409,0};
                // The accepted raw data is retained in compact replay arrays.
                // No complete capture workspace remains allocated after add.
                (void)capture.release(token);deliveryFit_={};state_="references";
            }else if(action=="/fit"&&body.empty()){
                if(kind_==Kind::Pump){if(delivery_.count()!=DeliveryRuns)return {409,0};deliveryFit_=delivery_.fit(base_,review_);}
                else {if(kind_==Kind::None||sensor_.count()!=(tare_?1u:3u))return {409,0};if(tare_){return {409,0};}else fit_=sensor_.fit(fitPolicy(),true);}
                state_=accepted()?"accepted":"rejected";
            }else if(action=="/save"&&body.empty()){
                if(!accepted()||kind_==Kind::None||(tare_&&!tareReady(now,live)))return {409,0};
                work_=Work::Save;requested_=now;state_="saving";
            }else return {400,0};
        }
        ++revision_;return snapshot(boot,now,live,out,cap);
    }
    // Called only after controller-owned Storage entry, from the same service
    // task. Pending means wait for distinct new raw receipts. No grant is
    // created by this service; existing control protections stay active.
    enum class Step:uint8_t {Waiting,Ok,Failed};
    template<class Io> Step step(uint64_t now,const MaintenanceStoragePermit& permit,const SamplePublication& latest,const SensorDiagnostic& raw,Io& deliveryIo){
        if(!pending()||!permit.allowed()||expired(now))return Step::Failed;
        if(work_==Work::Point){
            if(!started_){if(!latest.sequence||raw.publication.sequence!=latest.sequence)return Step::Waiting;
                if(!sensor_.begin(now,reference_,latest.sequence,true))return Step::Failed;
                started_=true;state_="capturing";return Step::Waiting;}
            // Operational publication is corrected; diagnostic carries raw
            // publication. Match sequence and timestamp before reusing the
            // isolated collector, which verifies the raw receipt itself.
            if(latest.sequence!=raw.publication.sequence||latest.sample.time!=raw.publication.sample.time)return Step::Waiting;
            if(!latest.sample.valid)return Step::Failed;
            const auto update=sensor_.poll(now,raw.publication,raw,true);
            if(update==PeripheralCalibration::Update::Complete){
                if(tare_){SensorCalibrationNvs store;if(!liveUpdate_||liveUpdate_->failed()||!store.effectivePressure(allowFactory_,previous_,previousFactory_))return Step::Failed;fit_=sensor_.tare(factoryTare_?PressureTareLimits::factory():PressureTareLimits::fromFit(fitPolicy()),previous_.slope,previous_.zero,true);}
                return Step::Ok;
            }
            return update==PeripheralCalibration::Update::Rejected?Step::Failed:Step::Waiting;
        }
        if(!accepted())return Step::Failed;
        if(tare_){
            if(!liveUpdate_||liveUpdate_->failed())return Step::Failed;
            const bool undo=work_==Work::Undo;
            const SensorCalibrationCoefficients desired=undo?previous_:SensorCalibrationCoefficients{RawSensorKind::Pressure1015,fit_.countsPerUnit,fit_.zeroCode,0,true};
            const double limit=undo?.5:.05;
            // The raw receipt and corrected publication must be from the same
            // fresh acquisition; don't persist a stale preview or pressurized reading.
            if(latest.sequence!=raw.publication.sequence||latest.sample.time!=raw.publication.sample.time||!latest.sample.valid||!diagnosticUsable(raw,RawSensorKind::Pressure1015,now,30000))return Step::Waiting;
            double corrected=0;if(!desired.convert(raw,now,30000,corrected)||std::fabs(corrected)>limit)return Step::Failed;
            if(!writeAttempted_){
                SensorCalibrationNvs store;SensorCalibrationCoefficients current{};
                const double expectedZero=undo?fit_.zeroCode:previous_.zero;
                bool currentFactory=false;
                if(!store.effectivePressure(allowFactory_,current,currentFactory)||currentFactory!=(!undo&&previousFactory_)||current.slope!=desired.slope||current.zero!=expectedZero||std::fabs(latest.sample.value)>.5f)return Step::Failed;
                CalibrationPreview candidate=fit_;candidate.countsPerUnit=desired.slope;candidate.zeroCode=desired.zero;
                writeAttempted_=true;updateToken_=revision_;ackSequence_=0;ackTime_=0;
                if(!store.store(RawSensorKind::Pressure1015,undo&&previousFactory_?nullptr:&candidate)||!liveUpdate_->request({updateToken_,desired}))return Step::Failed;
                return Step::Waiting;
            }
            PressureLiveUpdate::Receipt receipt{};
            if(liveUpdate_->receive(receipt)){if(receipt.token!=updateToken_)return Step::Failed;ackSequence_=receipt.sequence;}
            if(!ackSequence_||latest.sequence<ackSequence_)return Step::Waiting;
            if(std::fabs(double(latest.sample.value)-corrected)>.0001)return Step::Failed;
            ackTime_=latest.sample.time;return Step::Ok;
        }
        writeAttempted_=true;
        if(kind_==Kind::Pump){DeliveryCalibrationJournal journal;const auto opened=journal.openForMaintenance(deliveryIo,base_,review_,permit);if(opened!=JournalResult::Ok&&!(allowFactory_&&opened==JournalResult::Empty))return Step::Failed;
            const auto result=journal.commitReviewed(deliveryIo,review_,permit,deliveryFit_);return result==JournalResult::Ok||result==JournalResult::Unchanged?Step::Ok:Step::Failed;}
        SensorCalibrationNvs store;return store.store(rawKind(),&fit_)?Step::Ok:Step::Failed;
    }
    void finish(bool ok){
        if(!pending())return;
        if(work_==Work::Save||work_==Work::Undo){
            if(tare_){
                if(!ok)abortLiveIfUnconfirmed();
                if(ok){saved_=true;applied_=true;undoAvailable_=work_==Work::Save;state_=undoAvailable_?"saved":"undone";}
                else {saved_=writeAttempted_||work_==Work::Undo;applied_=!writeAttempted_&&work_==Work::Undo;undoAvailable_=applied_;state_=writeAttempted_?"save_unconfirmed":applied_?"saved":"save_failed";}
            }else{
            // A flash failure may be ambiguous. Don't attempt another
            // calibration in this boot after any actual commit attempt.
            saved_=ok||writeAttempted_;state_=ok?"saved":writeAttempted_?"save_unconfirmed":"save_failed";
            if(saved_)delivery_.releaseReplay();
            }
        }else if(ok)state_=tare_?(accepted()?"accepted":"rejected"):"references";
        else{sensor_.cancel();sensor_.reset(rawKind());fit_={};state_="capture_failed";}
        work_=Work::None;started_=false;writeAttempted_=false;if(revision_!=UINT32_MAX)++revision_;
    }
    bool pressureSelected()const{return kind_==Kind::Pressure;}
    bool pumpSelected()const{return kind_==Kind::Pump;}
    Work work()const{return work_;}
private:
    static constexpr std::string_view Path="/api/v1/calibration/runtime";
    static std::string_view part(std::string_view& s){auto n=s.find(' ');auto x=s.substr(0,n);s=n==s.npos?std::string_view{}:s.substr(n+1);return x;}
    bool available(Kind k)const{return configured_&&((factoryTare_&&k==Kind::Pressure)||(policy_.reviewed&&(k==Kind::Pressure?policy_.pressure.valid():k==Kind::Temperature?false:k==Kind::Pump&&policy_.pump)));}
    RawSensorKind rawKind()const{return kind_==Kind::Pressure?RawSensorKind::Pressure1015:RawSensorKind::Temperature31855;}
    const FitPolicy& fitPolicy()const{return kind_==Kind::Pressure?policy_.pressure:policy_.temperature;}
    bool accepted()const{return kind_==Kind::Pump?deliveryFit_.status==DeliveryStatus::AcceptedPreview:kind_!=Kind::None&&fit_.status==FitStatus::AcceptedPreview;}
    static bool tareReady(uint64_t now,const LiveTelemetry& live){return (idle(now,live)||startupTare(now,live))&&coldPressure(now,live);}
    void clear(LiveDeliveryCapture& capture){tare_=false;sensor_.cancel();delivery_.clear();fit_={};deliveryFit_={};kind_=Kind::None;if(capture.state()==LiveDeliveryCapture::State::Complete)capture.cancel();}
    ProfileApiReply snapshot(const char* boot,uint64_t now,const LiveTelemetry& live,char* out,size_t cap)const{
        const char* name=kind_==Kind::Pressure?"pressure":kind_==Kind::Temperature?"temperature":kind_==Kind::Pump?"pump":"none";
        const unsigned count=kind_==Kind::Pump?unsigned(delivery_.count()):kind_==Kind::None?0:sensor_.count();
        BoundedTextWriter w{out,cap};w.format("{\"boot_id\":\"%s\",\"revision\":%u,\"enabled\":%s,\"pressure\":%s,\"temperature\":%s,\"pump\":%s,\"kind\":\"%s\",\"state\":\"%s\",\"ready\":%s,\"pending\":%s,\"accepted\":%s,\"count\":%u,\"references\":[",boot,revision_,enabled()?"true":"false",available(Kind::Pressure)?"true":"false",available(Kind::Temperature)?"true":"false",available(Kind::Pump)?"true":"false",name,state_,(idle(now,live)||((tare_||kind_==Kind::None)&&startupTare(now,live)))?"true":"false",pending()?"true":"false",accepted()?"true":"false",count);
        for(unsigned i=0;i<count;++i){if(kind_==Kind::Pump)w.format("%s{\"reference\":%.9g,\"shot_id\":\"%llu\"}",i?",":"",delivery_.reference(i),static_cast<unsigned long long>(delivery_.shot(i)));else {const auto& p=sensor_.point(i);w.format("%s{\"reference\":%.9g,\"mean_code\":%.9g,\"samples\":%u}",i?",":"",p.reference,p.mean(),p.count);}}
        w.append("],\"result\":");
        if(kind_==Kind::Pump){w.format("{\"status\":%u,\"candidate\":%.9g,\"before\":%.9g,\"after\":%.9g,\"errors\":[",unsigned(deliveryFit_.status),deliveryFit_.candidate,deliveryFit_.legacyHoldoutRmse,deliveryFit_.candidateHoldoutRmse);for(unsigned i=0;i<6;++i)w.format("%s%.9g",i?",":"",deliveryFit_.candidateError[i]);w.append("],\"legacy_errors\":[");for(unsigned i=0;i<6;++i)w.format("%s%.9g",i?",":"",deliveryFit_.legacyError[i]);w.append("]}");}
        else{w.format("{\"status\":%u,\"slope\":%.9g,\"zero\":%.9g,\"offset\":%.9g,\"errors\":[%.9g,%.9g,%.9g],\"legacy_errors\":[%.9g,%.9g,%.9g]}",unsigned(fit_.status),fit_.countsPerUnit,fit_.zeroCode,fit_.temperatureOffset,fit_.correctedError[0],fit_.correctedError[1],fit_.correctedError[2],fit_.legacyError[0],fit_.legacyError[1],fit_.legacyError[2]);}
        w.format(",\"factory_tare_only\":%s",factoryTare_?"true":"false");
        w.format(",\"tare_supported\":true,\"tare\":%s,\"tare_ready\":%s,\"applied\":%s,\"undo_available\":%s,\"pressure_bar\":",tare_?"true":"false",tareReady(now,live)?"true":"false",applied_?"true":"false",undoAvailable_?"true":"false");if(displaySample(now,live.pressure,live.pressureAge))w.format("%.6g",double(live.pressure.value));else w.append("null");w.append("}");return w.ok?ProfileApiReply{200,w.pos}:ProfileApiReply{507,0};
    }
    RuntimeCalibrationPolicy policy_{};PumpCalibration base_{};DeliveryBootReview review_{};PeripheralCalibration sensor_;RuntimeDeliveryEvidence delivery_;
    PressureLiveUpdate* liveUpdate_=nullptr;SensorCalibrationCoefficients previous_{};uint32_t updateToken_=0;uint64_t ackSequence_=0,ackTime_=0;bool applied_=false,undoAvailable_=false,allowFactory_=false,previousFactory_=false,configured_=false,factoryTare_=false;
    CalibrationPreview fit_{};DeliveryPreview deliveryFit_{};Kind kind_=Kind::None;Work work_=Work::None;uint32_t revision_=1;uint64_t requested_=0;double reference_=0;bool started_=false,saved_=false,writeAttempted_=false,tare_=false;const char* state_="idle";
};
}
