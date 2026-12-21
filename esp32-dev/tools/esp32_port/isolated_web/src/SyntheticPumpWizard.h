#pragma once
// USB-only simulation. Deliberately no GPIO, line interrupts, physical
// actuator grants or operational calibration storage. Single web-worker owner.
#include "../../target/PumpMaintenanceSession.h"
#include <memory>
#include <new>
namespace gaggia::webbench {
using namespace target;
namespace wz=target::wizard;
// Simulation policy and fixture only; not qualified physical limits.
class SyntheticPumpWizard {
    static constexpr PumpCalibration baseline_{60,.27f,-.2f,12.f};
    static constexpr wz::Policy policy_{20,5000,30000000,1000000,20000,-.1,.8,1,2000,.01,.7,1.3,2,0,.02,.02,.05};
    static constexpr DeliveryPermit permitted_{{true,true,true},true,true};
    static constexpr wz::LocalGuards guards_{true,true,true,true,true,true,true,true,true,true,true};
    static constexpr wz::ReviewPermit approval_{true,true,true,true,true};
    static constexpr wz::MeasurementProvenance provenance_{true,true,true};
    static constexpr float pressure_=.2f;
    static constexpr std::string_view path_="/api/v1/calibration/automated";
    struct Work {
        std::array<FlowEvidenceWindow,256> training{};
        std::array<FlowEvidenceWindow,64> stage{};
        wz::PumpMaintenanceSession session;
        explicit Work(wz::WizardUiApi& api):session(api){}
    };
public:
    explicit SyntheticPumpWizard(wz::WizardUiApi& api):api_(api){}
    template<class Io> JournalResult boot(Io& io){const auto r=journal_.boot(io,registry_,{true,true,true});ready_=r==JournalResult::Ok||r==JournalResult::Empty;return r;}
    bool active()const{return bool(work_);}
    uint32_t revision()const{return registry_.observationRevision();}
    // Test-only saved observation, never production pump authority.
    const wz::Model* model()const{return registry_.observationModel();}
    static bool handles(std::string_view path){return path==path_||path.substr(0,path_.size()+1)=="/api/v1/calibration/automated/";}
    void cancel(const char* outcome="cancelled"){
        if(work_)work_->session.cancel();
        work_.reset();outcome_=outcome;actual_=0;next_=0;
    }
    // One simulated capture window per call. No real-time catch-up or real
    // output commands. Wall time is used for scheduling and inactivity only.
    void poll(uint64_t wall,bool idle){
        if(!work_)return;
        if(!idle||wall<lastContact_||wall-lastContact_>120000000){cancel("cancelled");return;}
        auto s=work_->session.snapshot();
        if(s.state==wz::SequenceState::Running){
            if(wall<next_)return;
            const unsigned rate=s.kind==wz::StageKind::Prime?10:s.quickVolume?20:rates_[s.knot];
            const uint64_t n=std::min<uint64_t>(remaining_,rate);
            if(!n){cancel("failed");return;}
            now_+=n*1000000/rate;total_+=n;remaining_-=n;
            // Deterministic fictitious water delivery, independent of fitted
            // candidate. Repeatable test fixture across successive sessions.
            actual_+=double(n)*PumpRegulation(baseline_).perClick(pressure_).value*(.82+.001*rate);
            if(!work_->session.tick(count(),{pressure_,now_-1,true},guards_,permitted_,true)){cancel("failed");return;}
            next_=wall+100000;return;
        }
        if(s.state==wz::SequenceState::Settling){if(wall<next_)return;now_+=200000;if(!work_->session.tick(count(),{pressure_,now_-1,true},guards_,permitted_,true)){cancel("failed");return;}}
        else ++now_;
        if(!work_->session.service(now_,true,guards_,permitted_,true,provenance_)){cancel("failed");return;}
    }
    template<class Io> ProfileApiReply handle(const ProfileApiRequest& req,const VerifiedAccess& access,uint64_t wall,bool idle,Io& io,char* out,size_t cap){
        if(!handles(req.path))return {404,0};
        if(!access.authenticated)return {401,0};
        if(!access.read)return {403,0};
        if(!out||cap<4608)return {507,0};
        const auto action=req.path.substr(path_.size());
        if(req.method==ApiMethod::Get){if(!action.empty()||!req.body.empty())return {400,0};if(work_)lastContact_=wall;poll(wall,idle);return snapshot(idle,out,cap);}
        if(req.method!=ApiMethod::Post)return {405,0};
        if(!access.write||!access.sameOrigin||!access.csrf)return {403,0};
        if(req.contentType!="application/octet-stream"&&action!="/measurement")return {415,0};
        if(!ready_||!idle||registry_.recoveryRequired())return {409,0};
        if(action=="/restore"){
            char generation[16]{};std::snprintf(generation,sizeof generation,"%u",registry_.generation());
            if(work_||!registry_.canRollback()||req.body!=generation)return {409,0};
            MaintenanceStoragePermit storage{true,true,true,{}};storage.view.mode=MachineMode::Storage;
            const auto r=registry_.changeDurably(journal_,io,wz::CalibrationChange::Rollback,registry_.generation(),0,approval_,storage);
            outcome_=r==JournalResult::Ok||r==JournalResult::Unchanged?"restored":"save_failed";
        }else if(action=="/start"){
            if(work_||serial_==UINT64_MAX||(req.body!="quick"&&req.body!="advanced"&&req.body!="verify"))return {409,0};
            if(!start(req.body=="advanced",wall,req.body=="verify"))return {503,0};
        }else{
            if(!work_)return {409,0};
            lastContact_=wall;poll(wall,idle);if(!work_)return {409,0};
            const auto s=work_->session.snapshot();
            if(action=="/measurement"){
                // Existing authenticated measurement parser and exact ticket
                // checking; same candidate fitter and verification service.
                auto r=api_.handle({ApiMethod::Post,"/api/v1/calibration/measurement",req.contentType,req.body},access,now_,out,cap);
                if(r.status!=202)return r;
                poll(wall,idle);return snapshot(idle,out,cap);
            }
            char token[64]{};const int n=std::snprintf(token,sizeof token,"%llu %llu",static_cast<unsigned long long>(s.session),static_cast<unsigned long long>(s.ticket));
            if(n<=0||req.body!=std::string_view(token,size_t(n)))return {409,0};
            if(action=="/ready"){
                if(!work_->session.authorize(s.session,s.ticket,true,count(),guards_,permitted_,true))return {409,0};
                remaining_=work_->session.snapshot().targetClicks;actual_=0;next_=wall+100000;
            }else if(action=="/cancel")cancel(verify_&&s.state==wz::SequenceState::PreviewDone?"verified":verify_&&work_->session.rejected()?"verification_failed":"cancelled");
            else if(action=="/save"){
                if(verify_||s.state!=wz::SequenceState::PreviewDone||work_->session.rejected())return {409,0};
                MaintenanceStoragePermit storage{true,true,true,{}};storage.view.mode=MachineMode::Storage;
                const auto r=work_->session.save(registry_,journal_,io,guards_,permitted_,true,approval_,storage);
                cancel(r==JournalResult::Ok||r==JournalResult::Unchanged?"saved":"save_failed");
            }else return {404,0};
        }
        poll(wall,idle);return snapshot(idle,out,cap);
    }
private:
    CountSnapshot count()const{return {now_,total_,true,60};}
    bool start(bool advanced,uint64_t wall,bool verify){
        verify_=verify;
        wz::SequencePlan p{};p.mode=verify?wz::Mode::VerifyVolume:advanced?wz::Mode::GuidedVolume:wz::Mode::QuickVolume;
        p.prime={25,10,12,2000000};p.demands[0]=40;p.training={40,0,500,30000000};p.edgeRate=60;p.baselineRevision=1;p.existingRevision=revision();p.settleUs=200000;p.waitUs=900000000;p.maxSessionUs=3600000000ULL;p.verificationHardClicks=500;p.holdouts[0].id=101;p.holdouts[0].hardClicks=500;p.holdouts[0].maxUs=30000000;
        if(advanced){p.demands={20,40,50,0,0};for(size_t k=0;k<3;++k){p.volumeTraining[k]={20,0,400,30000000};p.holdouts[k].id=101+k;p.holdouts[k].hardClicks=400;p.holdouts[k].maxUs=30000000;}if(!wz::configureGuidedVolumes(p,baseline_,policy_,pressure_))return false;}
        else if(!(verify?wz::configureVerifyVolume(p,baseline_,registry_.observationModel(),policy_,pressure_):wz::configureQuickVolume(p,baseline_,registry_.observationModel(),policy_,pressure_)))return false;
        work_.reset(new(std::nothrow) Work(api_));if(!work_)return false;
        ++now_;if(!work_->session.begin(++serial_,p,policy_,baseline_,registry_,work_->training.data(),work_->training.size(),work_->stage.data(),work_->stage.size(),count(),guards_,permitted_,true)){cancel("failed");return false;}
        actual_=0;lastContact_=wall;outcome_="active";return true;
    }
    ProfileApiReply snapshot(bool idle,char* out,size_t cap){
        // The ordinary wizard API remains the single schema for verification.
        char data[wz::WizardUiApi::MaxReplyBytes]{};
        constexpr VerifiedAccess owner{true,true,true,true,true};
        auto r=api_.handle({ApiMethod::Get,"/api/v1/calibration",{},{}},owner,now_,data,sizeof data);
        if(r.status!=200)return r;
        const auto s=work_?work_->session.snapshot():wz::SequenceSnapshot{};
        BoundedTextWriter w{out,cap};w.format("{\"simulation\":true,\"ready\":%s,\"active\":%s,\"outcome\":\"%s\",\"saved_revision\":%u,\"generation\":%u,\"can_restore\":%s,\"fixture_ml\":%.9g,\"fixture_g\":%.9g,\"stage_progress\":%.6g,\"state\":%u,\"kind\":%u,\"stage\":%u,\"total\":%u,\"session\":\"%llu\",\"ticket\":\"%llu\",\"expected_ml\":%.9g,\"flow_level\":%u,\"wizard\":",ready_&&idle&&!registry_.recoveryRequired()?"true":"false",work_?"true":"false",outcome_,revision(),registry_.generation(),registry_.canRollback()?"true":"false",actual_,actual_*wz::density(20),s.state==wz::SequenceState::Running&&s.targetClicks?1.-double(remaining_)/double(s.targetClicks):0.,unsigned(s.state),unsigned(s.kind),unsigned(s.index),unsigned(s.total),static_cast<unsigned long long>(s.session),static_cast<unsigned long long>(s.ticket),s.expectedMl,s.quickVolume?1u:unsigned(s.knot));
        w.append(data);w.append("}");return w.ok?ProfileApiReply{200,w.pos}:ProfileApiReply{507,0};
    }
    wz::WizardUiApi& api_;wz::PumpCalibrationRegistry registry_{baseline_,1,60,policy_};wz::PumpCalibrationJournal journal_;
    std::unique_ptr<Work> work_;bool ready_=false,verify_=false;uint64_t serial_=0,now_=1000,total_=0,lastContact_=0,next_=0,remaining_=0;
    double actual_=0;const char* outcome_="idle";
    inline static constexpr unsigned rates_[3]{10,20,25};
};
}
