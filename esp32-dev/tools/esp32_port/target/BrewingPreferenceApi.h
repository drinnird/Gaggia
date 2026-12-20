#pragma once
#include "StopPreferenceService.h"
#include <atomic>
namespace gaggia::target {
struct BrewingPrefs {uint32_t id=ProfileLibrary::FactoryIdBase+1,recipeRevision=1,prefill=0;};
inline bool operator==(BrewingPrefs a,BrewingPrefs b){return a.id==b.id&&a.recipeRevision==b.recipeRevision&&a.prefill==b.prefill;}
inline bool brewingPrefsValid(BrewingPrefs p,const ProfileLibrary& bank){const auto* r=bank.find(p.id);return r&&r->revision==p.recipeRevision&&p.prefill<=1&&(!p.prefill||r->program.count<Program::Capacity);}
class BrewingPreferenceJournal {
public:
    static constexpr size_t ImageSize=24;
    bool ready()const{return ready_&&!uncertain_;}
    BrewingPrefs value()const{return value_;}
    bool matches(BrewingPrefs p)const{return ready()&&active_>=0&&value_==p;}
    template<class Io> JournalResult boot(Io& io,const ProfileLibrary& bank,const BootStoragePermit& permit){
        if(!permit.allowed()||ready_)return JournalResult::Busy;
        auto a=inspect(io,0),b=inspect(io,1);
        if(a.status==SlotRead::IoError||b.status==SlotRead::IoError)return JournalResult::IoError;
        if(!a.valid&&!b.valid){if(a.status!=SlotRead::Missing||b.status!=SlotRead::Missing)return JournalResult::Corrupt;const auto* first=bank.find(ProfileLibrary::FactoryIdBase+1);if(!first)return JournalResult::Unavailable;value_={first->id,first->revision,0};ready_=true;return JournalResult::Empty;}
        if(a.valid&&b.valid&&a.seq==b.seq&&!(a.value==b.value))return JournalResult::Conflict;
        active_=a.valid&&(!b.valid||a.seq>=b.seq)?0:1;auto c=active_==0?a:b;seq_=c.seq;value_=c.value;ready_=true;return JournalResult::Ok;
    }
    template<class Io> JournalResult commit(Io& io,BrewingPrefs p,const ProfileLibrary& bank,const MaintenanceStoragePermit& permit){
        if(!permit.allowed())return JournalResult::Busy;
        if(!ready())return JournalResult::Unavailable;
        if(!brewingPrefsValid(p,bank))return JournalResult::Corrupt;
        if(active_>=0&&value_==p){const auto bytes=encode(seq_,value_);if(io.matches(active_,bytes.data(),bytes.size())==SlotMatch::Equal)return JournalResult::Unchanged;uncertain_=true;return JournalResult::VerifyFailed;}
        if(seq_==UINT32_MAX)return JournalResult::Conflict;
        const auto bytes=encode(seq_+1,p);int dest=active_==0?1:0;
        if(!io.write(dest,bytes.data(),bytes.size())){uncertain_=true;return JournalResult::IoError;}
        if(io.matches(dest,bytes.data(),bytes.size())!=SlotMatch::Equal){uncertain_=true;return JournalResult::VerifyFailed;}
        active_=dest;++seq_;value_=p;return JournalResult::Ok;
    }
private:
    static constexpr uint32_t Magic=0x31504247;
    struct Candidate{SlotRead status=SlotRead::Invalid;bool valid=false;uint32_t seq=0;BrewingPrefs value{};};
    static void put(uint8_t* p,uint32_t v){for(unsigned i=0;i<4;++i)p[i]=uint8_t(v>>(8*i));}
    static uint32_t get(const uint8_t* p){uint32_t v=0;for(unsigned i=0;i<4;++i)v|=uint32_t(p[i])<<(8*i);return v;}
    static std::array<uint8_t,ImageSize> encode(uint32_t seq,BrewingPrefs p){std::array<uint8_t,ImageSize> b{};put(b.data(),Magic);put(b.data()+4,seq);put(b.data()+8,p.id);put(b.data()+12,p.recipeRevision);put(b.data()+16,p.prefill);put(b.data()+20,ProfileLibrary::checksum(b.data(),20));return b;}
    template<class Io> static Candidate inspect(Io& io,int slot){Candidate c;std::array<uint8_t,ImageSize> b{};size_t n=0;c.status=io.read(slot,b.data(),b.size(),n);if(c.status!=SlotRead::Ok||n!=b.size()||get(b.data())!=Magic||get(b.data()+20)!=ProfileLibrary::checksum(b.data(),20))return c;c.seq=get(b.data()+4);c.value={get(b.data()+8),get(b.data()+12),get(b.data()+16)};c.valid=c.seq&&c.value.id&&c.value.recipeRevision&&c.value.prefill<=1;return c;}
    BrewingPrefs value_{};uint32_t seq_=0;int active_=-1;bool ready_=false,uncertain_=false;
};
// Service owns profile identity; controller owns prefill and rechecks real switches.
// No flash, no output grant, no remote start, no cross-core access to library.
class BrewingPreferenceService {
    enum class State:uint32_t {Empty,Pending,Receipt};
public:
    explicit BrewingPreferenceService(BrewingPreferenceJournal& j):journal_(j){}
    bool boot(const ProfileLibrary& bank){if(ready_||!journal_.ready())return false;current_=journal_.value();if(!brewingPrefsValid(current_,bank)){const auto* first=bank.find(ProfileLibrary::FactoryIdBase+1);if(!first)return false;current_={first->id,first->revision,0};fallback_=true;++revision_;}ready_=true;return true;}
    BrewingPrefs value()const{return current_;}uint32_t revision()const{return ready_?revision_:0;}
    bool pending()const{return state_.load(std::memory_order_acquire)!=State::Empty;}
    bool durable()const{return journal_.matches(current_);}
    bool fallback()const{return fallback_;}
    bool submit(const ProfileLibrary& bank,uint32_t expected,uint32_t generation,BrewingPrefs value,uint64_t now){
        if(!ready_||pending()||revision_==UINT32_MAX||expected!=revision_||generation!=bank.generation()||!brewingPrefsValid(value,bank))return false;
        requested_=value;requestedAt_=now;last_=SettingsOutcome::Busy;state_.store(State::Pending,std::memory_order_release);return true;
    }
    void consume(MachineShadow& machine,const MachineInput& input,uint64_t now){
        if(state_.load(std::memory_order_acquire)!=State::Pending)return;
        outcome_=now>=requestedAt_&&now-requestedAt_<=500000&&machine.applyBasketPrefill(requested_.prefill!=0,input)?SettingsOutcome::Applied:SettingsOutcome::Busy;
        state_.store(State::Receipt,std::memory_order_release);
    }
    void poll(){if(state_.load(std::memory_order_acquire)!=State::Receipt)return;last_=outcome_;if(outcome_==SettingsOutcome::Applied){if(!(current_==requested_))++revision_;current_=requested_;fallback_=false;}state_.store(State::Empty,std::memory_order_release);}
    // A profile edit/delete may invalidate the exact startup revision while
    // the machine is running. Reconcile metadata on catalog changes, not on
    // every service tick. Do not alter the active extraction or prefill state.
    bool reconcile(const ProfileLibrary& bank){
        if(!ready_||pending())return false;
        if(checkedGeneration_==bank.generation()&&checkedRevision_==revision_)return true;
        if(!brewingPrefsValid(current_,bank)){
            const auto* first=bank.find(ProfileLibrary::FactoryIdBase+1);
            if(!first||revision_==UINT32_MAX)return false;
            const BrewingPrefs replacement{first->id,first->revision,current_.prefill};
            if(!brewingPrefsValid(replacement,bank))return false;
            current_=replacement;++revision_;fallback_=true;
        }
        checkedGeneration_=bank.generation();checkedRevision_=revision_;return true;
    }
    ProfileApiReply handle(const ProfileApiRequest& req,const VerifiedAccess& a,const ProfileLibrary& bank,uint64_t now,char* out,size_t cap){
        if(!a.authenticated)return {401,0};
        if(!a.read)return {403,0};
        if(!ready_)return {503,0};
        if(!out||cap<256)return {507,0};
        poll();
        if(!pending()&&!reconcile(bank))return {409,0};
        if(req.method==ApiMethod::Put){if(!a.write||!a.sameOrigin||!a.csrf)return {403,0};if(req.contentType!="application/octet-stream")return {415,0};auto text=req.body;uint32_t f[5]{};for(size_t i=0;i<5;++i){auto at=text.find(' ');if((i==4)!=(at==text.npos)||!decimalPreference(text.substr(0,at),f[i]))return {400,0};if(i<4)text.remove_prefix(at+1);}if(!submit(bank,f[0],f[1],{f[2],f[3],f[4]},now))return {409,0};}
        else if(req.method!=ApiMethod::Get)return {405,0};else if(!req.body.empty())return {400,0};
        BoundedTextWriter w{out,cap};w.format("{\"revision\":%u,\"generation\":%u,\"id\":%u,\"recipe_revision\":%u,\"prefill\":%u,\"pending\":%s,\"applied\":%s,\"durable\":%s,\"fallback\":%s,\"startup_valid\":%s}",unsigned(revision_),unsigned(bank.generation()),unsigned(current_.id),unsigned(current_.recipeRevision),unsigned(current_.prefill),pending()?"true":"false",last_==SettingsOutcome::Applied?"true":"false",durable()?"true":"false",fallback_?"true":"false",brewingPrefsValid(current_,bank)?"true":"false");return w.ok?ProfileApiReply{req.method==ApiMethod::Put?202u:200u,w.pos}:ProfileApiReply{507,0};
    }
private:
    static_assert(std::atomic<State>::is_always_lock_free);
    BrewingPreferenceJournal& journal_;BrewingPrefs current_{},requested_{};uint32_t revision_=1,checkedGeneration_=0,checkedRevision_=0;uint64_t requestedAt_=0;bool ready_=false,fallback_=false;std::atomic<State> state_{State::Empty};SettingsOutcome outcome_=SettingsOutcome::Busy,last_=SettingsOutcome::Busy;
};
}
