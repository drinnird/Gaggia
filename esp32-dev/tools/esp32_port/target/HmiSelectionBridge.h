#pragma once
// Bounded cross-owner join. UART owns intent production/result intake;
// the existing profile service owns catalog, API and receipt collection.
// Only the controller consumes ProfileSelection. No physical authority.
#include "LegacyHmiInput.h"
#include "ProfileApi.h"
#include "LiveDisplay.h"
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
struct HmiSelectionStatus {ProfileResult admission=ProfileResult::Invalid;SelectionReceipt receipt{};HmiAction action=HmiAction::SelectFavorite;uint32_t generation=UINT32_MAX,slot=UINT32_MAX;HmiMainFields main{};uint16_t deciC=0;uint32_t context=0;HmiPhaseFields phase{};int page=-1;};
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
    if(s.action==HmiAction::ProfileTemperature&&s.admission==ProfileResult::Ok)text="Temp in RAM; reselect";
    else if((s.action==HmiAction::EditMain||s.action==HmiAction::EditPhase)&&s.admission==ProfileResult::Ok)text="Profile in RAM; reselect";
    else if((s.action==HmiAction::ReadMain||s.action==HmiAction::EditMain||s.action==HmiAction::ReadTemperature||s.action==HmiAction::ReadPhase||s.action==HmiAction::EditPhase)&&s.admission==ProfileResult::Invalid)text="Use web profile editor";
    else if(s.admission==ProfileResult::Ok&&s.receipt.ticket&&s.receipt.result==SelectionResult::Applied)text="Profile selected";
    else if(s.admission==ProfileResult::Busy||(s.admission==ProfileResult::Ok&&s.receipt.result==SelectionResult::Busy))text="Machine busy";
    else if(s.admission==ProfileResult::Conflict)text="Profile changed; retry";
    char cmd[64];const int n=std::snprintf(cmd,sizeof cmd,"popupMSG.t0.txt=\"%s\"",text);
    if(n>0&&size_t(n)<sizeof cmd){b.append(cmd);b.append("page popupMSG");}return b;
}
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
    void poll(uint64_t now,ProfileApi& api,uint32_t generation){
        generation_.store(generation,std::memory_order_release);
        if(!labelsPublished_||labelGeneration_!=generation){auto snapshot=api.localFavoriteLabels();if(snapshot.generation==generation&&labels_.put(snapshot)){labelsPublished_=true;labelGeneration_=generation;}}
        if(serviceTicket_){SelectionReceipt r{};if(!api.takeLocalReceipt(r))return;
            const HmiSelectionStatus s{r.ticket==serviceTicket_?ProfileResult::Ok:ProfileResult::Invalid,r};
            serviceTicket_=0;publish(s);return;}
        if(replyPending_){publish(reply_);return;}
        FavoriteIntent v{};if(!intents_.take(v))return;
        if(now<v.created||now-v.created>500000){publish({ProfileResult::Conflict,{},v.action});return;}
        if(v.action==HmiAction::ProfileTemperature){publish({api.editLocalFavoriteTemperature(v.generation,v.slot,v.deciC),{},v.action});return;}
        if(v.action==HmiAction::ReadMain||v.action==HmiAction::ReadTemperature){HmiSelectionStatus s{};s.action=v.action;s.generation=v.generation;s.slot=v.slot;s.context=v.context;
            s.admission=v.action==HmiAction::ReadMain?api.readLocalMain(v.generation,v.slot,s.main):api.readLocalFavoriteTemperature(v.generation,v.slot,s.deciC);publish(s);return;}
        if(v.action==HmiAction::ReadPhase){HmiSelectionStatus s{};s.action=v.action;s.generation=v.generation;s.slot=v.slot;s.context=v.context;s.page=v.page;s.admission=api.readLocalPhase(v.generation,v.slot,v.page,s.phase);publish(s);return;}
        if(v.action==HmiAction::EditPhase){publish({api.editLocalPhase(v.generation,v.slot,v.page,v.phase),{},v.action});return;}
        if(v.action==HmiAction::EditMain){publish({api.editLocalMain(v.generation,v.slot,v.main),{},v.action});return;}
        const auto r=api.submitLocalFavorite(v.generation,v.slot,serviceTicket_);
        if(r!=ProfileResult::Ok)publish({r,{}});
    }
private:
    void publish(const HmiSelectionStatus& s){reply_=s;replyPending_=!results_.put(s);}
    HmiSlot<HmiFavoriteLabels> labels_;uint32_t labelGeneration_=0;bool labelsPublished_=false;
    HmiSlot<FavoriteIntent> intents_;HmiSlot<HmiSelectionStatus> results_;
    std::atomic<uint32_t> generation_{UINT32_MAX};uint32_t serviceTicket_=0;
    HmiSelectionStatus reply_{};bool replyPending_=false,displayPending_=false;
};
}
