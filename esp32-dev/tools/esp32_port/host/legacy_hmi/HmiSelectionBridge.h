#pragma once
// Bounded cross-owner join. UART owns intent production/result intake;
// the existing profile service owns catalog, API and receipt collection.
// Only the controller consumes ProfileSelection. No physical authority.
#include "LegacyHmiInput.h"
#include "LegacyHmiProfileAccess.h"
#include "../../target/LiveDisplay.h"
#include "../../target/OperationalStatus.h"
#include <atomic>
namespace gaggia::target {
template<class T> class HmiSlot {
public:
    bool put(const T& v){if(full_.load(std::memory_order_acquire))return false;value_=v;full_.store(1,std::memory_order_release);return true;}
    bool take(T& v){if(!full_.load(std::memory_order_acquire))return false;v=value_;full_.store(0,std::memory_order_release);return true;}
private:
    static_assert(std::atomic<uint32_t>::is_always_lock_free,"HMI requires lock-free mailbox");
    std::atomic<uint32_t> full_{0};T value_{};
};
struct HmiSelectionStatus {ProfileResult admission=ProfileResult::Invalid;SelectionReceipt receipt{};HmiAction action=HmiAction::SelectFavorite;uint32_t generation=UINT32_MAX,slot=UINT32_MAX;HmiMainFields main{};uint16_t deciC=0;uint32_t context=0;HmiPhaseFields phase{};int page=-1;DurabilityState storage=DurabilityState::Unavailable;};
// Only sanitized ASCII is allowed on the Nextion command channel. Even a
// malformed local snapshot must not inject commands or 0xff terminators.
inline DisplayBatch hmiFavoriteBatch(const HmiFavoriteLabels& labels){
    DisplayBatch batch;
    for(size_t i=0;i<labels.names.size();++i){const auto& name=labels.names[i];size_t n=0;
        while(n<name.size()&&name[n]){const auto c=static_cast<unsigned char>(name[n]);if(c<32||c>126||c=='"'||c=='\\')return {}; ++n;}
        if(n==name.size()||!n)return {};
        char cmd[64];const int len=std::snprintf(cmd,sizeof cmd,"home.qPf%u.txt=\"%s\"",unsigned(i+1),name.data());
        if(len<=0||size_t(len)>=sizeof cmd||!batch.append(cmd))return {};
    }return batch;
}
inline DisplayBatch hmiMainBatch(const HmiMainFields& f){DisplayBatch b;for(size_t i=0;i<f.value.size();++i){if(f.value[i]>10000||!b.number(HmiMainNames[i],int(f.value[i])))return {};}return b;}
inline DisplayBatch hmiPhaseBatch(int page,const HmiPhaseFields& f){DisplayBatch b;for(size_t i=0;i<hmiPhaseFieldCount(page);++i){if(f.value[i]>10000||!b.number(hmiPhaseField(page,i),int(f.value[i])))return {};}return b;}
inline DisplayBatch hmiSelectionNotice(const HmiSelectionStatus& s){
    DisplayBatch b;const char* text="Profile unavailable";
    if(s.action==HmiAction::SaveStatus&&s.admission==ProfileResult::Ok){
        switch(s.storage){
        case DurabilityState::Matches:text="Last verified save matches";break;
        case DurabilityState::Changed:text="Unsaved; local service needed";break;
        case DurabilityState::NoRecord:text="No verified save; local service";break;
        case DurabilityState::Uncertain:text="Storage uncertain; recover first";break;
        default:text="Save unavailable";break;
        }
    }
    else if(s.action==HmiAction::ProfileTemperature&&s.admission==ProfileResult::Ok)text="Temp in RAM; reselect";
    else if((s.action==HmiAction::EditMain||s.action==HmiAction::EditPhase)&&s.admission==ProfileResult::Ok)text="Profile in RAM; reselect";
    else if((s.action==HmiAction::ReadMain||s.action==HmiAction::EditMain||s.action==HmiAction::ReadTemperature||s.action==HmiAction::ReadPhase||s.action==HmiAction::EditPhase)&&s.admission==ProfileResult::Invalid)text="Use web profile editor";
    else if(s.admission==ProfileResult::Ok&&s.receipt.ticket&&s.receipt.result==SelectionResult::Applied)text="Profile selected";
    else if(s.admission==ProfileResult::Busy||(s.admission==ProfileResult::Ok&&s.receipt.result==SelectionResult::Busy))text="Machine busy";
    else if(s.admission==ProfileResult::Conflict)text="Profile changed; retry";
    char cmd[64];const int n=std::snprintf(cmd,sizeof cmd,"popupMSG.t0.txt=\"%s\"",text);
    if(n>0&&size_t(n)<sizeof cmd){b.append(cmd);b.append("page popupMSG");}return b;
}
// Keep the initiating UI context on every outcome, including rejected and
// delayed operations. A receipt may arrive after the user leaves the page.
inline HmiSelectionStatus hmiStatus(const FavoriteIntent& v,ProfileResult r){
    HmiSelectionStatus s{};s.admission=r;s.action=v.action;s.generation=v.generation;s.slot=v.slot;s.context=v.context;s.page=v.page;return s;
}
inline bool hmiCurrentContext(const HmiSelectionStatus& s,uint32_t context,int page){return s.context==context&&s.page==page;}
class HmiSelectionBridge {
public:
    uint32_t generation()const{return generation_.load(std::memory_order_acquire);}
    bool takeLabels(HmiFavoriteLabels& out){return labels_.take(out);}
    bool pending()const{return displayPending_;} // UART owner only
    bool submit(const FavoriteIntent& intent){
        if(displayPending_||!intents_.put(intent))return false;
        displayPending_=true;return true;
    }
    bool take(HmiSelectionStatus& s){if(!results_.take(s))return false;displayPending_=false;return true;}
    // One service owner only; call periodically even with no HTTPS client.
    void poll(uint64_t now,ProfileApi& api,uint32_t generation,StorageStatus storage={}){
        generation_.store(generation,std::memory_order_release);
        if(!labelsPublished_||labelGeneration_!=generation){auto snapshot=api.localFavoriteLabels();if(snapshot.generation==generation&&labels_.put(snapshot)){labelsPublished_=true;labelGeneration_=generation;}}
        if(serviceTicket_){SelectionReceipt r{};if(!api.takeLocalReceipt(r))return;
            auto s=hmiStatus(serviceIntent_,r.ticket==serviceTicket_?ProfileResult::Ok:ProfileResult::Invalid);s.receipt=r;
            serviceTicket_=0;publish(s);return;}
        if(replyPending_){publish(reply_);return;}
        FavoriteIntent v{};if(!intents_.take(v))return;
        auto s=hmiStatus(v,ProfileResult::Invalid);
        if(now<v.created||now-v.created>500000){s.admission=ProfileResult::Conflict;publish(s);return;}
        if(v.generation!=generation){s.admission=ProfileResult::Conflict;publish(s);return;}
        if(v.action==HmiAction::SaveStatus){
            if(v.page>=0&&v.page<=15){s.admission=ProfileResult::Ok;s.storage=storage.profiles;}
            publish(s);return; // read-only; never queues a write
        }
        if(!hmiQueryPage(v.action,v.page)){publish(s);return;}
        switch(v.action){
        case HmiAction::ProfileTemperature:s.admission=LegacyHmiProfileAccess::editLocalFavoriteTemperature(api,v.generation,v.slot,v.deciC);break;
        case HmiAction::ReadMain:s.admission=LegacyHmiProfileAccess::readLocalMain(api,v.generation,v.slot,s.main);break;
        case HmiAction::ReadTemperature:s.admission=LegacyHmiProfileAccess::readLocalFavoriteTemperature(api,v.generation,v.slot,s.deciC);break;
        case HmiAction::ReadPhase:s.admission=LegacyHmiProfileAccess::readLocalPhase(api,v.generation,v.slot,v.page,s.phase);break;
        case HmiAction::EditPhase:s.admission=LegacyHmiProfileAccess::editLocalPhase(api,v.generation,v.slot,v.page,v.phase);break;
        case HmiAction::EditMain:s.admission=LegacyHmiProfileAccess::editLocalMain(api,v.generation,v.slot,v.main);break;
        case HmiAction::SelectFavorite:
            s.admission=api.submitLocalFavorite(v.generation,v.slot,serviceTicket_);
            if(s.admission==ProfileResult::Ok){serviceIntent_=v;return;}break;
        default:break; // unknown action must never become a selection
        }
        publish(s);
    }
private:
    void publish(const HmiSelectionStatus& s){reply_=s;replyPending_=!results_.put(s);}
    HmiSlot<HmiFavoriteLabels> labels_;uint32_t labelGeneration_=0;bool labelsPublished_=false;
    HmiSlot<FavoriteIntent> intents_;HmiSlot<HmiSelectionStatus> results_;
    std::atomic<uint32_t> generation_{UINT32_MAX};uint32_t serviceTicket_=0;FavoriteIntent serviceIntent_{};
    HmiSelectionStatus reply_{};bool replyPending_=false,displayPending_=false;
};
}
