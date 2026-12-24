#pragma once
// Service/controller single-owner preference exchange; no actuation authority.
#include "StopPreferenceService.h"
namespace gaggia::target {
struct ThermalPrefs {uint32_t steamC=140,delta=1,offsetHalf=0;};
inline bool operator==(ThermalPrefs a,ThermalPrefs b){return a.steamC==b.steamC&&a.delta==b.delta&&a.offsetHalf==b.offsetHalf;}
inline bool thermalPrefsValid(ThermalPrefs p,const MachineSettings& c){return p.steamC>=110&&p.steamC<=140&&p.delta<=1&&p.offsetHalf<=30&&p.steamC<=c.thermal.steamTemp&&p.steamC>c.thermal.brewTemp+p.offsetHalf*.5f&&p.steamC>c.phaseLimits.temperatureMax+p.offsetHalf*.5f&&p.steamC>c.policy.minTemperature&&p.steamC<c.policy.maxTemperature;}
struct ThermalSnapshot {uint32_t revision=0;ThermalPrefs value{};};
struct ThermalReceipt {uint32_t ticket=0;SettingsOutcome outcome=SettingsOutcome::Invalid;ThermalSnapshot snapshot{};};
class ThermalPreferenceMailbox {
    enum class State:uint32_t {Empty,Pending,Receipt};
    static constexpr uint32_t MaxRevision=0xfffffu;
    static_assert(std::atomic<uint32_t>::is_always_lock_free&&std::atomic<State>::is_always_lock_free);
public:
    ThermalSnapshot snapshot()const{auto w=published_.load(std::memory_order_acquire);return {w>>11,{110+((w>>1)&31),w&1,(w>>6)&31}};}
    bool submit(uint32_t rev,ThermalPrefs p,uint32_t& ticket){
        ticket=0;if(!rev||snapshot().revision!=rev||state_.load(std::memory_order_acquire)!=State::Empty||next_==UINT32_MAX||p.steamC<110||p.steamC>140||p.delta>1||p.offsetHalf>30)return false;
        request_={++next_,rev,p};ticket=next_;state_.store(State::Pending,std::memory_order_release);return true;
    }
    void consume(MachineShadow& machine,const MachineInput& input){
        if(!current_.revision){const auto t=machine.steamTarget();if(std::isfinite(t)&&t>=110&&t<=140&&std::floor(t)==t){current_={1,{uint32_t(t),machine.brewDeltaEnabled()?1u:0u,uint32_t(machine.brewTemperatureOffset()*2)}};publish();}}
        if(state_.load(std::memory_order_acquire)!=State::Pending)return;
        auto outcome=SettingsOutcome::Busy;
        if(!current_.revision||request_.revision!=current_.revision)outcome=SettingsOutcome::Conflict;
        else if(machine.view().mode==MachineMode::Idle&&input.rinse==RinseState::Disarmed&&!input.brew&&!input.steam&&input.selection==Selection::None&&!input.stop&&!input.inputFault){
            if(current_.revision==MaxRevision&&!(current_.value==request_.value))outcome=SettingsOutcome::Exhausted;
            else if(machine.applyThermalPreferences(float(request_.value.steamC),request_.value.delta!=0,input,false,request_.value.offsetHalf*.5f)){
                if(!(current_.value==request_.value)){++current_.revision;current_.value=request_.value;publish();}outcome=SettingsOutcome::Applied;
            }else outcome=SettingsOutcome::Invalid;
        }
        receipt_={request_.ticket,outcome,current_};state_.store(State::Receipt,std::memory_order_release);
    }
    bool take(ThermalReceipt& out){if(state_.load(std::memory_order_acquire)!=State::Receipt)return false;out=receipt_;state_.store(State::Empty,std::memory_order_release);return true;}
private:
    void publish(){published_.store((current_.revision<<11)|(current_.value.offsetHalf<<6)|((current_.value.steamC-110)<<1)|current_.value.delta,std::memory_order_release);}
    struct Request{uint32_t ticket=0,revision=0;ThermalPrefs value{};};
    std::atomic<uint32_t> published_{0};std::atomic<State> state_{State::Empty};Request request_{};ThermalReceipt receipt_{};ThermalSnapshot current_{};uint32_t next_=0;
};
// A/B journal uses a separate record so legacy brew-temperature and display
// settings survive unchanged. CRC/readback detects corruption, not authority.
class ThermalPreferenceJournal {
public:
    static constexpr size_t ImageSize=20;
    bool ready()const{return ready_&&!uncertain_;}
    ThermalPrefs value()const{return value_;}
    bool matches(ThermalSnapshot s)const{return ready()&&active_>=0&&!legacy_&&s.revision&&s.value==value_;}
    bool needsMigration()const{return ready()&&legacy_;}
    template<class Io> JournalResult boot(Io& io,const MachineSettings& c,const BootStoragePermit& permit){
        if(!permit.allowed()||ready_)return JournalResult::Busy;
        const auto a=inspect(io,0,c),b=inspect(io,1,c);
        if(a.status==SlotRead::IoError||b.status==SlotRead::IoError)return JournalResult::IoError;
        if(!a.valid&&!b.valid){if(a.status!=SlotRead::Missing||b.status!=SlotRead::Missing)return JournalResult::Corrupt;
            if(!std::isfinite(c.thermal.steamTemp)||c.thermal.steamTemp<110||c.thermal.steamTemp>140||std::floor(c.thermal.steamTemp)!=c.thermal.steamTemp)return JournalResult::Corrupt;
            value_={uint32_t(c.thermal.steamTemp),c.thermal.brewDelta?1u:0u,uint32_t(c.thermal.brewOffset*2)};if(!thermalPrefsValid(value_,c))return JournalResult::Corrupt;ready_=true;return JournalResult::Empty;}
        if(a.valid&&b.valid&&a.seq==b.seq&&!(a.value==b.value))return JournalResult::Conflict;
        active_=a.valid&&(!b.valid||a.seq>=b.seq)?0:1;const auto picked=active_==0?a:b;seq_=picked.seq;value_=picked.value;legacy_=picked.legacy;ready_=true;return JournalResult::Ok;
    }
    template<class Io> JournalResult commit(Io& io,ThermalSnapshot s,const MachineSettings& c,const MaintenanceStoragePermit& permit){
        if(!permit.allowed())return JournalResult::Busy;
        if(!ready()||!s.revision)return JournalResult::Unavailable;
        if(!thermalPrefsValid(s.value,c))return JournalResult::Corrupt;
        if(active_>=0&&!legacy_&&s.value==value_){auto b=encode(seq_,value_);auto m=io.matches(active_,b.data(),b.size());if(m!=SlotMatch::Equal)uncertain_=true;return m==SlotMatch::Equal?JournalResult::Unchanged:JournalResult::VerifyFailed;}
        if(seq_==UINT32_MAX)return JournalResult::Conflict;
        auto b=encode(seq_+1,s.value);const int dest=active_==0?1:0;
        if(!io.write(dest,b.data(),b.size())){uncertain_=true;return JournalResult::IoError;}
        if(io.matches(dest,b.data(),b.size())!=SlotMatch::Equal){uncertain_=true;return JournalResult::VerifyFailed;}
        active_=dest;legacy_=false;++seq_;value_=s.value;return JournalResult::Ok;
    }
private:
    static constexpr uint32_t Magic=0x32544847,OldMagic=0x31544847; // GHT2 / GHT1
    struct Candidate{SlotRead status=SlotRead::Invalid;bool valid=false,legacy=false;uint32_t seq=0;ThermalPrefs value{};};
    static void put(uint8_t* p,uint32_t v){for(unsigned i=0;i<4;++i)p[i]=uint8_t(v>>(8*i));}
    static uint32_t get(const uint8_t* p){uint32_t v=0;for(unsigned i=0;i<4;++i)v|=uint32_t(p[i])<<(8*i);return v;}
    static std::array<uint8_t,ImageSize> encode(uint32_t seq,ThermalPrefs v){std::array<uint8_t,ImageSize> b{};put(b.data(),Magic);put(b.data()+4,seq);put(b.data()+8,v.steamC);put(b.data()+12,v.delta|(v.offsetHalf<<1));put(b.data()+16,ProfileLibrary::checksum(b.data(),16));return b;}
    template<class Io> static Candidate inspect(Io& io,int slot,const MachineSettings& c){Candidate a;std::array<uint8_t,ImageSize> b{};size_t n=0;a.status=io.read(slot,b.data(),b.size(),n);if(a.status!=SlotRead::Ok||n!=b.size()||(get(b.data())!=Magic&&get(b.data())!=OldMagic)||get(b.data()+16)!=ProfileLibrary::checksum(b.data(),16))return a;a.seq=get(b.data()+4);a.legacy=get(b.data())==OldMagic;auto bits=get(b.data()+12);if(a.legacy&&bits>1)return a;a.value={get(b.data()+8),bits&1,a.legacy?uint32_t(c.thermal.brewOffset*2):bits>>1};a.valid=a.seq&&thermalPrefsValid(a.value,c);return a;}
    ThermalPrefs value_{};uint32_t seq_=0;int active_=-1;bool ready_=false,uncertain_=false,legacy_=false;
};
class ThermalPreferenceApi {
public:
    ThermalPreferenceApi(ThermalPreferenceMailbox& m,const ThermalPreferenceJournal& j):mailbox_(m),journal_(j){}
    ThermalSnapshot snapshot()const{return mailbox_.snapshot();}
    bool durable()const{return journal_.matches(snapshot());}
    bool pending()const{return pending_!=0;}
    bool submit(uint32_t revision,ThermalPrefs v,uint32_t& ticket){poll();ticket=0;if(pending_||!mailbox_.submit(revision,v,ticket))return false;pending_=ticket;last_={};return true;}
    void poll(){if(pending_){ThermalReceipt r{};if(mailbox_.take(r)){last_=r.ticket==pending_?r:ThermalReceipt{};pending_=0;}}}
    bool receipt(uint32_t ticket,ThermalReceipt& out){poll();if(!ticket||last_.ticket!=ticket)return false;out=last_;return true;}
    ProfileApiReply handle(const ProfileApiRequest& req,const VerifiedAccess& access,char* out,size_t cap){
        if(!access.authenticated)return {401,0};
        if(!access.read)return {403,0};
        if(!out||cap<192)return {507,0};
        poll();
        constexpr std::string_view base="/api/v1/thermal-preferences";BoundedTextWriter w{out,cap};
        if(req.path==base){
            if(req.method==ApiMethod::Get){if(!req.body.empty())return {400,0};auto s=snapshot();if(!s.revision)return {503,0};writeSnapshot(w,s);}
            else if(req.method==ApiMethod::Put){if(!access.write||!access.sameOrigin||!access.csrf)return {403,0};if(req.contentType!="application/octet-stream")return {415,0};
                auto a=req.body.find(' ');if(a==req.body.npos)return {400,0};auto b=req.body.find(' ',a+1);if(b==req.body.npos)return {400,0};uint32_t rev=0;ThermalPrefs v=snapshot().value;auto c=req.body.find(' ',b+1);
                if(!decimalPreference(req.body.substr(0,a),rev)||!decimalPreference(req.body.substr(a+1,b-a-1),v.steamC)||!decimalPreference(req.body.substr(b+1,c==req.body.npos?c:c-b-1),v.delta)||(c!=req.body.npos&&!decimalPreference(req.body.substr(c+1),v.offsetHalf))||v.steamC<110||v.steamC>140||v.delta>1||v.offsetHalf>30)return {400,0};
                uint32_t ticket=0;if(!submit(rev,v,ticket))return {409,0};w.format("{\"ticket\":%u,\"state\":\"pending\"}",unsigned(ticket));return {202,w.pos};}
            else return {405,0};
        }else{
            constexpr std::string_view prefix="/api/v1/thermal-preferences/receipt/";if(req.path.substr(0,prefix.size())!=prefix)return {404,0};if(req.method!=ApiMethod::Get)return {405,0};if(!req.body.empty())return {400,0};uint32_t id=0;if(!decimalPreference(req.path.substr(prefix.size()),id)||!id)return {404,0};
            if(id==pending_)w.format("{\"ticket\":%u,\"state\":\"pending\"}",unsigned(id));
            else if(id==last_.ticket){auto r=last_;const char* state=r.outcome==SettingsOutcome::Applied?"applied":r.outcome==SettingsOutcome::Busy?"busy":r.outcome==SettingsOutcome::Conflict?"conflict":r.outcome==SettingsOutcome::Exhausted?"exhausted":"invalid";w.format("{\"ticket\":%u,\"state\":\"%s\",\"revision\":%u,\"steam_c\":%u,\"brew_delta\":%u,\"brew_offset_half_c\":%u,\"durable\":%s}",unsigned(id),state,unsigned(r.snapshot.revision),unsigned(r.snapshot.value.steamC),unsigned(r.snapshot.value.delta),unsigned(r.snapshot.value.offsetHalf),journal_.matches(r.snapshot)?"true":"false");}
            else return {404,0};
        }return w.ok?ProfileApiReply{200,w.pos}:ProfileApiReply{507,0};
    }
private:
    void writeSnapshot(BoundedTextWriter& w,ThermalSnapshot s)const{w.format("{\"revision\":%u,\"steam_c\":%u,\"brew_delta\":%u,\"brew_offset_half_c\":%u,\"durable\":%s}",unsigned(s.revision),unsigned(s.value.steamC),unsigned(s.value.delta),unsigned(s.value.offsetHalf),journal_.matches(s)?"true":"false");}
    ThermalPreferenceMailbox& mailbox_;const ThermalPreferenceJournal& journal_;uint32_t pending_=0;ThermalReceipt last_{};
};
}
