#pragma once
// Bounded cross-owner join. UART owns intent production/result intake;
// the existing profile service owns catalog, API and receipt collection.
// Only the controller consumes ProfileSelection. No physical authority.
#include "LegacyHmiInput.h"
#include "ProfileApi.h"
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
struct HmiSelectionStatus {ProfileResult admission=ProfileResult::Invalid;SelectionReceipt receipt{};};
class HmiSelectionBridge {
public:
    uint32_t generation()const{return generation_.load(std::memory_order_acquire);}
    bool pending()const{return displayPending_;} // UART owner only
    bool submit(const FavoriteIntent& intent){
        if(displayPending_||!intents_.put(intent))return false;
        displayPending_=true;return true;
    }
    bool take(HmiSelectionStatus& s){if(!results_.take(s))return false;displayPending_=false;return true;}
    // One service owner only; call periodically even with no HTTPS client.
    void poll(uint64_t now,ProfileApi& api,uint32_t generation){
        generation_.store(generation,std::memory_order_release);
        if(serviceTicket_){SelectionReceipt r{};if(!api.takeLocalReceipt(r))return;
            const HmiSelectionStatus s{r.ticket==serviceTicket_?ProfileResult::Ok:ProfileResult::Invalid,r};
            serviceTicket_=0;publish(s);return;}
        if(replyPending_){publish(reply_);return;}
        FavoriteIntent v{};if(!intents_.take(v))return;
        if(now<v.created||now-v.created>500000){publish({ProfileResult::Conflict,{}});return;}
        const auto r=api.submitLocalFavorite(v.generation,v.slot,serviceTicket_);
        if(r!=ProfileResult::Ok)publish({r,{}});
    }
private:
    void publish(const HmiSelectionStatus& s){reply_=s;replyPending_=!results_.put(s);}
    HmiSlot<FavoriteIntent> intents_;HmiSlot<HmiSelectionStatus> results_;
    std::atomic<uint32_t> generation_{UINT32_MAX};uint32_t serviceTicket_=0;
    HmiSelectionStatus reply_{};bool replyPending_=false,displayPending_=false;
};
}
