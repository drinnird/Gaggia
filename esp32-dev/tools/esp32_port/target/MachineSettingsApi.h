#pragma once
// Single producer/service, single consumer/controller. The only writable
// setting is the default brew target, in exact decimal tenths of a degree C.
// No calibration/safety/actuation/flash authority. No waiting in either owner.
#include "ProfileApi.h"
#include <atomic>
#include <cstdio>
#include <cstdarg>
namespace gaggia::target {
struct BrewSettingsSnapshot {uint32_t revision=0;uint16_t deciC=0;};
enum class SettingsOutcome:uint8_t {Applied,Busy,Conflict,Invalid,Exhausted};
struct BrewSettingsReceipt {uint32_t ticket=0;SettingsOutcome outcome=SettingsOutcome::Invalid;BrewSettingsSnapshot snapshot{};};
class BrewSettingsMailbox {
    enum class State:uint32_t {Empty,Pending,Receipt};
    static constexpr uint32_t MaxRevision=0xfffff;
    static_assert(std::atomic<uint32_t>::is_always_lock_free&&std::atomic<State>::is_always_lock_free,"Require lock-free publication");
    static BrewSettingsSnapshot unpack(uint32_t word){return {word>>12,uint16_t(word&0xfff)};}
public:
    BrewSettingsSnapshot snapshot()const{return unpack(published_.load(std::memory_order_acquire));}
    bool submit(uint32_t revision,uint16_t deci,uint32_t& ticket){
        ticket=0;
        if(!revision||revision!=snapshot().revision||state_.load(std::memory_order_acquire)!=State::Empty||next_==UINT32_MAX)return false;
        request_={++next_,revision,deci};ticket=next_;state_.store(State::Pending,std::memory_order_release);return true;
    }
    void consume(MachineShadow& machine,const MachineInput& input){
        if(!initialized_){
            initialized_=true;const float c=machine.defaultBrewTemperature();
            if(std::isfinite(c)&&c>=0&&c<=409.5f){const auto deci=uint16_t(std::round(c*10));
        if(float(deci)/10==c){current_={1,deci};publish();}}
        }
        if(state_.load(std::memory_order_acquire)!=State::Pending)return;
        auto outcome=SettingsOutcome::Busy;
        if(!current_.revision||request_.revision!=current_.revision)outcome=SettingsOutcome::Conflict;
        else if(input.rinse==RinseState::Disarmed&&machine.view().mode==MachineMode::Idle&&!input.brew&&!input.steam&&input.selection==Selection::None&&!input.stop&&!input.inputFault){
            if(current_.revision==MaxRevision&&current_.deciC!=request_.deci)outcome=SettingsOutcome::Exhausted;
            else if(machine.applyDefaultBrewTemperature(float(request_.deci)/10,input)){
                if(current_.deciC!=request_.deci){++current_.revision;current_.deciC=request_.deci;publish();}
                outcome=SettingsOutcome::Applied;
            }else outcome=SettingsOutcome::Invalid;
        }
        receipt_={request_.ticket,outcome,current_};state_.store(State::Receipt,std::memory_order_release);
    }
    bool take(BrewSettingsReceipt& out){if(state_.load(std::memory_order_acquire)!=State::Receipt)return false;out=receipt_;state_.store(State::Empty,std::memory_order_release);return true;}
private:
    void publish(){published_.store((current_.revision<<12)|current_.deciC,std::memory_order_release);}
    struct Request {uint32_t ticket=0,revision=0;uint16_t deci=0;};
    std::atomic<uint32_t> published_{0};std::atomic<State> state_{State::Empty};Request request_{};BrewSettingsReceipt receipt_{};BrewSettingsSnapshot current_{};uint32_t next_=0;bool initialized_=false;
};
class MachineSettingsApi {
public:
    explicit MachineSettingsApi(BrewSettingsMailbox& mailbox):mailbox_(mailbox){}
    static bool handles(std::string_view path){return path=="/api/v1/settings"||path.substr(0,17)=="/api/v1/settings/";}
    void poll(){if(!pending_)return;BrewSettingsReceipt r{};
        if(mailbox_.take(r)){last_=r.ticket==pending_?r:BrewSettingsReceipt{};pending_=0;}}
    ProfileApiReply handle(const ProfileApiRequest& req,const VerifiedAccess& access,uint64_t,char* out,size_t cap){
        if(!access.authenticated)return {401,0};
        if(!access.read)return {403,0};
        poll();
        if(!out||!cap)return {507,0};
        out[0]=0;
        if(req.path=="/api/v1/settings"){
            if(req.method!=ApiMethod::Get)return {405,0};
        if(!req.body.empty())return {400,0};
            const auto s=mailbox_.snapshot();
        if(!s.revision)return {503,0};
            return json(out,cap,200,"{\"revision\":%u,\"brew_temperature_deci_c\":%u}",unsigned(s.revision),unsigned(s.deciC));
        }
        if(!handles(req.path)||req.path.size()>128)return {404,0};
        auto suffix=req.path.substr(17);uint32_t value=0;
        if(suffix.substr(0,8)=="receipt/"){
            if(!parse(suffix.substr(8),value)||!value)return {404,0};
        if(req.method!=ApiMethod::Get)return {405,0};
        if(!req.body.empty())return {400,0};
            if(value==pending_)return json(out,cap,200,"{\"ticket\":%u,\"state\":\"pending\"}",unsigned(value));
            if(value!=last_.ticket)return {404,0};
            const auto r=last_;
            const char* state=r.outcome==SettingsOutcome::Applied?"applied":r.outcome==SettingsOutcome::Busy?"busy":r.outcome==SettingsOutcome::Conflict?"conflict":r.outcome==SettingsOutcome::Exhausted?"exhausted":"invalid";
            return json(out,cap,200,"{\"ticket\":%u,\"state\":\"%s\",\"revision\":%u,\"brew_temperature_deci_c\":%u}",unsigned(r.ticket),state,unsigned(r.snapshot.revision),unsigned(r.snapshot.deciC));
        }
        if(!parse(suffix,value)||!value)return {404,0};
        if(req.method!=ApiMethod::Put)return {405,0};
        if(!access.write||!access.sameOrigin||!access.csrf)return {403,0};
        if(req.contentType!="application/json")return {415,0};
        uint32_t deci=0;
        if(!parse(req.body,deci)||deci<850||deci>980)return {400,0}; // provisional candidate UI range; controller independently validates
        if(cap<256)return {507,0};
        if(pending_||!mailbox_.submit(value,uint16_t(deci),pending_))return {409,0};
        last_={};
        return json(out,cap,202,"{\"ticket\":%u,\"state\":\"pending\"}",unsigned(pending_));
    }
private:
    static bool parse(std::string_view s,uint32_t& out){out=0;
        if(s.empty()||s.size()>10||(s.size()>1&&s.front()=='0'))return false;
        for(char c:s){if(c<'0'||c>'9'||out>(UINT32_MAX-unsigned(c-'0'))/10)return false;out=out*10+unsigned(c-'0');}return true;}
    static ProfileApiReply json(char* out,size_t cap,unsigned status,const char* fmt,...) __attribute__((format(printf,4,5))){va_list args;va_start(args,fmt);const int n=std::vsnprintf(out,cap,fmt,args);va_end(args);
        if(n<0||size_t(n)>=cap){out[0]=0;return {507,0};}return {status,size_t(n)};}
    BrewSettingsMailbox& mailbox_;uint32_t pending_=0;BrewSettingsReceipt last_{};
};
}
