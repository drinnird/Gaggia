#pragma once
// Service owner / bounded HTTPS worker exchange. Never executes a brew or
// persists a recipe. The worker has no access to the controller or radio owner.
#include "Gen3Compatibility.h"
#include "ProfileApi.h"
#include "StationOwner.h"
#include <atomic>
#include <memory>
#include <new>
namespace gaggia::target {
struct OnlineRecipeEntry {ProfileName name{};std::array<char,41> sha{};uint32_t size=0;};
struct OnlineCatalog {static constexpr size_t Capacity=64;std::array<OnlineRecipeEntry,Capacity> rows{};size_t count=0;};
enum class OnlineView:uint8_t {Empty,FetchingCatalog,Catalog,FetchingRecipe,Preview,Failed,Incompatible};
class OnlineProfileService {
    enum class State:uint32_t {Empty,Pending,Working,Ready};
public:
    struct Request {bool catalog=false;OnlineRecipeEntry entry{};uint64_t deadline=0;};
    struct Reply {std::unique_ptr<OnlineCatalog> catalog;NativeRecipe recipe{};bool ok=false,incompatible=false;};
    void workerAvailable(bool available){available_.store(available,std::memory_order_release);}
    bool available()const{return available_.load(std::memory_order_acquire);}
    bool busy()const{return state_.load(std::memory_order_acquire)!=State::Empty;}
    bool eligible()const{return eligible_&&available();}
    OnlineView view()const{return view_;}
    const OnlineCatalog& catalog()const{static constexpr OnlineCatalog empty{};return catalog_?*catalog_:empty;}
    const NativeRecipe* preview()const{return view_==OnlineView::Preview?&preview_:nullptr;}
    uint32_t previewRevision()const{return view_==OnlineView::Preview?revision_:0;}
    void cancel(){cancelled_.store(true,std::memory_order_release);discard_=true;catalog_.reset();preview_={};view_=OnlineView::Empty;}
    void backToCatalog(){if(!busy()&&(view_==OnlineView::Preview||view_==OnlineView::Incompatible||view_==OnlineView::Failed)){preview_={};view_=catalog().count?OnlineView::Catalog:OnlineView::Empty;}}
    bool refresh(uint64_t now){if(!eligible()||busy())return false;catalog_.reset();preview_={};return start({true,{},0},now);}
    bool open(size_t i,uint64_t now){if(!eligible()||busy()||view_!=OnlineView::Catalog||i>=catalog().count)return false;preview_={};return start({false,catalog().rows[i],0},now);}
    // Service owner only. Network identity is read by the original station
    // owner; stale results never cross a changed link, busy machine or timeout.
    void poll(uint64_t now,StationLink link,bool idle,bool synced){
        eligible_=link.ready()&&idle&&synced;link_=link;
        if((catalog().count&&(!link.ready()||link.epoch!=catalogEpoch_))||(!eligible_&&(busy()||view_!=OnlineView::Empty)))cancel();
        if(busy()&&(now>=request_.deadline||!link.ready()||link.epoch!=requestEpoch_)){cancel();}
        if(state_.load(std::memory_order_acquire)!=State::Ready)return;
        if(!discard_&&eligible_&&link.epoch==requestEpoch_&&now<request_.deadline){
            if(reply_->ok&&request_.catalog&&reply_->catalog){catalog_=std::move(reply_->catalog);catalogEpoch_=link.epoch;view_=OnlineView::Catalog;}
            else if(reply_->ok&&!request_.catalog&&revision_<0xfffffffeu){preview_=reply_->recipe;++revision_;view_=OnlineView::Preview;}
            else view_=reply_->incompatible?OnlineView::Incompatible:OnlineView::Failed;
        }else{view_=OnlineView::Empty;catalog_.reset();preview_={};catalogEpoch_=0;}
        reply_.reset();state_.store(State::Empty,std::memory_order_release);
    }
    // Worker owns reply exclusively between takeWork and finishWork.
    bool takeWork(Request& out){auto expected=State::Pending;if(!state_.compare_exchange_strong(expected,State::Working,std::memory_order_acq_rel))return false;out=request_;return true;}
    Reply& workerReply(){return *reply_;}
    bool cancelled()const{return cancelled_.load(std::memory_order_acquire);}
    void finishWork(){state_.store(State::Ready,std::memory_order_release);}
private:
    bool start(Request r,uint64_t now){if(now>UINT64_MAX-10000000)return false;reply_.reset(new(std::nothrow) Reply);if(!reply_){view_=OnlineView::Failed;return false;}if(r.catalog){reply_->catalog.reset(new(std::nothrow) OnlineCatalog{});if(!reply_->catalog){reply_.reset();view_=OnlineView::Failed;return false;}}r.deadline=now+10000000;request_=r;requestEpoch_=link_.epoch;discard_=false;cancelled_.store(false,std::memory_order_release);view_=r.catalog?OnlineView::FetchingCatalog:OnlineView::FetchingRecipe;state_.store(State::Pending,std::memory_order_release);return true;}
    static_assert(std::atomic<State>::is_always_lock_free);
    std::atomic<State> state_{State::Empty};std::atomic<bool> available_{false},cancelled_{false};
    Request request_{};std::unique_ptr<Reply> reply_;StationLink link_{};std::unique_ptr<OnlineCatalog> catalog_;NativeRecipe preview_{};
    uint32_t requestEpoch_=0,catalogEpoch_=0,revision_=0x80000000u;bool eligible_=false,discard_=false;OnlineView view_=OnlineView::Empty;
};
}
