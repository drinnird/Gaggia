#pragma once
#include "OperationalPumpLink.h"
#include <memory>
#include <new>
namespace gaggia::target::wizard {
// Service owner. The web can request a stage; only a current local panel
// confirmation authorizes it. Evidence is returned by the controller after
// the physical grant has been withdrawn. No GPIO or synthetic measurements.
class OperationalPumpService {
    static constexpr std::string_view path_="/api/v1/calibration/automated";
    struct Work {
        std::array<FlowEvidenceWindow,9*OperationalPumpPolicy::StageCapacity> training{};
        std::array<FlowEvidenceWindow,OperationalPumpPolicy::StageCapacity> stage{};
        PumpMaintenanceSession session;
        explicit Work(WizardUiApi& api):session(api){}
    };
public:
    OperationalPumpService(const OperationalPumpPolicy& p,const PumpCalibration& base):p_(p),base_(base),registry_(base,1,p.edgeRate,p.evidence),link_(p,base.mainsHz){}
    static bool handles(std::string_view path){return path==path_||path.substr(0,path_.size()+1)=="/api/v1/calibration/automated/";}
    OperationalPumpLink& link(){return link_;}
    template<class Io> JournalResult boot(Io& io,const BootStoragePermit& permit){auto r=journal_.boot(io,registry_,permit);ready_=r==JournalResult::Ok||r==JournalResult::Empty;return r;}
    PumpDeliveryCurve curve()const{
        PumpDeliveryCurve c{};const auto* m=registry_.observationModel();if(!m)return c;
        c.baseline=m->baseline;c.revision=m->revision;c.edgeRate=m->edgeRate;c.count=unsigned(m->count);c.lowPressure=m->lowPressure;c.highPressure=m->highPressure;
        for(size_t i=0;i<m->count;++i){c.rates[i]=m->knots[i].rate;c.factors[i]=m->knots[i].factor;}return c;
    }
    bool active()const{return bool(work_);}
    bool restoring()const{return active()&&restore_;}
    const char* outcome()const{return outcome_;}
    unsigned progressPercent()const{return running_&&status_.target&&status_.ticket==snapshot().ticket?unsigned(std::min(100.,100.*double(status_.clicks)/double(status_.target))):0;}

    bool savePending()const{return active()&&save_;}
    bool saveWritten()const{return written_;}
    SequenceSnapshot snapshot()const{return work_&&begun_?work_->session.snapshot():SequenceSnapshot{};}
    bool awaitingLocal()const{return active()&&armed_&&!save_&&begun_&&snapshot().state==SequenceState::AwaitReady;}
    uint32_t sessionId()const{return active()?serial_:0;}
    // Called by the verified native UART panel service, not by HTTP.
    bool localConfirm(uint64_t now,uint64_t session,uint64_t ticket,uint64_t touchedAt){
        if(!awaitingLocal()||session!=serial_||ticket!=snapshot().ticket||touchedAt<armedAt_||touchedAt>now||!current(now)||!status_.owned||!status_.off)return false;
        const auto s=snapshot();const auto g=guards();
        if(!work_->session.authorize(s.session,s.ticket,true,status_.count,g,permit_,true))return false;
        const auto a=snapshot();const auto maxUs=a.kind==StageKind::Prime?p_.primeUs:p_.stageUs;
        if(!link_.stage({serial_,a.ticket,status_.count,a.targetClicks,maxUs,a.shadowDemand})){cancel("failed");return false;}
        armed_=false;running_=true;return true;
    }
    void localCancel(){if(active()&&!save_)cancel();}
    void cancel(const char* result="cancelled"){
        if(work_)work_->session.cancel();
        receiptPending_=false;link_.release();work_.reset();begun_=armed_=running_=save_=written_=restore_=false;outcome_=result;
    }
    // Call on the existing service task. No new storage operation occurs here.
    void poll(uint64_t now,bool available){
        PhysicalWizardStatus s{};if(link_.read(s))status_=s;
        // Drain stale evidence after a cancelled session before any new stage.
        if(!receiptPending_&&link_.receipt(receipt_))receiptPending_=true;
        if(receiptPending_){
            if(active()&&running_&&receipt_.session==serial_&&receipt_.ticket==snapshot().ticket){
                if(!receipt_.size||receipt_.size>receipt_.windows.size()){cancel("failed");return;}
                if(!status_.off||status_.count.timeUs<receipt_.windows[receipt_.size-1].count.timeUs){if(!current(now)||status_.failed||now<contact_||now-contact_>5000000){cancel("failed");return;}link_.heartbeat();return;}
                const auto g=guards();if(!current(now)||!status_.owned||!status_.off||!receipt_.size||receipt_.size>receipt_.windows.size()){cancel("failed");return;}
                for(size_t i=0;i<receipt_.size;++i){const auto& w=receipt_.windows[i];if(!work_->session.tick(w.count,w.pressure,g,permit_,true)){cancel("failed");return;}}
                lastTick_=receipt_.windows[receipt_.size-1].count.timeUs;running_=false;
            }
            receiptPending_=false;
        }
        if(!active())return;
        if(save_&&written_)return; // wait for the actual controller storage receipt
        if(!available||now<contact_||now-contact_>5000000||now<startedAt_||now-startedAt_>p_.sessionUs){cancel("cancelled");return;}
        link_.heartbeat();
        if(status_.session!=serial_){if(now-startedAt_>1000000)cancel("failed");return;}
        if(!current(now)||status_.failed){cancel("failed");return;}
        if(save_){return;} // physical storage state validated separately
        if(!status_.owned){if(begun_||now-startedAt_>1000000)cancel("failed");return;}
        if(restore_){if(status_.off){save_=true;written_=false;}return;}
        if(!begun_){if(!status_.off)return;if(!work_->session.begin(serial_,plan_,p_.evidence,base_,registry_,work_->training.data(),work_->training.size(),work_->stage.data(),work_->stage.size(),status_.count,guards(),permit_,true)){cancel("failed");return;}begun_=true;lastTick_=status_.count.timeUs;}
        if(running_)return;
        if(!status_.off){cancel("failed");return;}
        auto v=snapshot();
        if(status_.count.timeUs>lastTick_&&v.state!=SequenceState::PreviewDone&&!work_->session.rejected()){
            if(!work_->session.tick(status_.count,{},guards(),permit_,true)){cancel("failed");return;}lastTick_=status_.count.timeUs;
        }
        if(!work_->session.service(status_.count.timeUs,true,guards(),permit_,true,provenance_)){cancel("failed");return;}
    }
    template<class Io> JournalResult write(Io& io,const MaintenanceStoragePermit& storage,uint64_t now){
        if(!savePending()||written_||!current(now)||status_.mode!=MachineMode::Storage||!status_.off||!storage.allowed())return JournalResult::Busy;
        auto g=guards();g.exclusiveOwner=true;
        const ReviewPermit approval{true,true,true,true,true};
        auto r=restore_?registry_.changeDurably(journal_,io,CalibrationChange::Rollback,restoreGeneration_,0,approval,storage):work_->session.save(registry_,journal_,io,g,permit_,true,approval,storage);written_=true;return r;
    }
    void storageFinished(bool ok){if(save_)cancel(ok&&written_?(restore_?"restored":"saved"):"save_failed");}
    ProfileApiReply handle(const ProfileApiRequest& req,const VerifiedAccess& access,uint64_t now,bool available,char* out,size_t cap){
        if(!handles(req.path))return {404,0};
        if(!access.authenticated)return {401,0};
        if(!access.read)return {403,0};
        if(!out||cap<4608)return {507,0};
        const auto action=req.path.substr(path_.size());
        if(req.method==ApiMethod::Get){if(!action.empty()||!req.body.empty())return {400,0};if(active())contact_=now;
        poll(now,available);return reply(now,available,out,cap);}
        if(req.method!=ApiMethod::Post)return {405,0};
        if(!access.write||!access.sameOrigin||!access.csrf)return {403,0};
        if(req.contentType!="application/octet-stream"&&action!="/measurement")return {415,0};
        if(active())contact_=now;
        poll(now,available);
        if(action=="/start"||action=="/restore"){
            if(active()||!canStart(now,available)||serial_==UINT32_MAX)return {409,0};
            const bool restore=action=="/restore";
            if(restore){char generation[16]{};std::snprintf(generation,sizeof generation,"%u",registry_.generation());if(!registry_.canRollback()||req.body!=generation)return {409,0};}
            else if((req.body!="quick"&&req.body!="advanced"&&req.body!="verify")||!p_.makePlan(req.body=="advanced",base_,registry_,plan_,req.body=="verify",status_.count.edgeRate))return {409,0};
            work_.reset(new(std::nothrow) Work(api_));if(!work_)return {503,0};
            restore_=restore;restoreGeneration_=registry_.generation();++serial_;contact_=startedAt_=now;lastTick_=0;outcome_="starting";link_.engage(serial_,status_.count.edgeRate);
        }else{
            if(!active()||save_)return {409,0};
            const auto s=snapshot();
            if(action=="/measurement"){
                if(!begun_||running_||!current(now)||!status_.off||!status_.owned)return {409,0};
                auto r=api_.handle({ApiMethod::Post,"/api/v1/calibration/measurement",req.contentType,req.body},access,status_.count.timeUs,out,cap);if(r.status!=202)return r;
                poll(now,available);return reply(now,available,out,cap);
            }
            char token[64]{};const int n=std::snprintf(token,sizeof token,"%llu %llu",static_cast<unsigned long long>(serial_),static_cast<unsigned long long>(s.ticket));
            if(n<=0||req.body!=std::string_view(token,size_t(n)))return {409,0};
            if(action=="/cancel")cancel(plan_.standalone()&&s.state==SequenceState::PreviewDone?"verified":plan_.standalone()&&work_->session.rejected()?"verification_failed":"cancelled");
            else if(action=="/ready"){
                if(!begun_||s.state!=SequenceState::AwaitReady||armed_||!status_.owned||!status_.off)return {409,0};
                armed_=true;armedAt_=now;
            }else if(action=="/save"){
                if(plan_.standalone()||!begun_||s.state!=SequenceState::PreviewDone||work_->session.rejected()||!status_.owned||!status_.off)return {409,0};
                save_=true;written_=false;
            }else return {404,0};
        }
        return reply(now,available,out,cap);
    }
private:
    bool current(uint64_t now)const{return status_.healthy&&status_.count.valid&&status_.count.timeUs<=now&&now-status_.count.timeUs<=100000;}
    bool canStart(uint64_t now,bool available)const{return ready_&&available&&!registry_.recoveryRequired()&&current(now)&&status_.mode==MachineMode::Idle&&!status_.session;}
    LocalGuards guards()const{const bool healthy=status_.healthy&&!status_.failed;return {healthy,healthy,status_.owned||status_.mode==MachineMode::Storage,true,healthy,healthy,healthy,healthy,true,true,true};}
    ProfileApiReply reply(uint64_t now,bool available,char* out,size_t cap){
        // Avoid placing an additional 4 KiB buffer on the service stack.
        auto data=std::unique_ptr<char[]>(new(std::nothrow) char[WizardUiApi::MaxReplyBytes]);if(!data)return {503,0};
        constexpr VerifiedAccess owner{true,true,true,true,true};auto r=api_.handle({ApiMethod::Get,"/api/v1/calibration",{},{}},owner,status_.count.timeUs,data.get(),WizardUiApi::MaxReplyBytes);if(r.status!=200)return r;
        const auto s=snapshot();const bool started=active()&&begun_;
        const double progress=running_&&status_.target&&status_.ticket==s.ticket?std::min(1.,double(status_.clicks)/double(status_.target)):0;
        BoundedTextWriter w{out,cap};w.format("{\"simulation\":false,\"ready\":%s,\"active\":%s,\"outcome\":\"%s\",\"saved_revision\":%u,\"generation\":%u,\"can_restore\":%s,\"fixture_ml\":0,\"fixture_g\":0,\"stage_progress\":%.6g,\"state\":%u,\"kind\":%u,\"stage\":%u,\"total\":%u,\"session\":\"%llu\",\"ticket\":\"%llu\",\"expected_ml\":%.9g,\"flow_level\":%u,\"local_ready_pending\":%s,\"saving\":%s,\"starting\":%s,\"wizard\":",canStart(now,available)&&!active()?"true":"false",started?"true":"false",active()?(begun_?"active":"starting"):outcome_,registry_.observationRevision(),registry_.generation(),registry_.canRollback()?"true":"false",progress,unsigned(s.state),unsigned(s.kind),unsigned(s.index),unsigned(s.total),static_cast<unsigned long long>(active()?serial_:0),static_cast<unsigned long long>(s.ticket),s.expectedMl,s.quickVolume?1u:unsigned(s.knot),armed_?"true":"false",save_?"true":"false",active()&&!begun_?"true":"false");
        w.append(data.get());w.append("}");return w.ok?ProfileApiReply{200,w.pos}:ProfileApiReply{507,0};
    }
    const OperationalPumpPolicy p_;const PumpCalibration base_;PumpCalibrationRegistry registry_;PumpCalibrationJournal journal_;OperationalPumpLink link_;
    WizardUiApi api_;std::unique_ptr<Work> work_;SequencePlan plan_{};PhysicalWizardStatus status_{};PhysicalWizardReceipt receipt_{};
    static constexpr DeliveryPermit permit_{{true,true,true},true,true};static constexpr MeasurementProvenance provenance_{true,true,true};
    bool receiptPending_=false,ready_=false,begun_=false,armed_=false,running_=false,save_=false,written_=false,restore_=false;uint32_t serial_=0,restoreGeneration_=0;uint64_t contact_=0,startedAt_=0,armedAt_=0,lastTick_=0;const char* outcome_="idle";
};
}
