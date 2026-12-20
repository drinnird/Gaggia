#pragma once
#include "ProfileLibrary.h"
#include "MachineShadow.h"
#include <atomic>
namespace gaggia::target {
// One trusted service owner, one controller owner; one outstanding request.
// No external authentication, actuator or start command interface.
enum class SelectionResult : uint8_t { Applied, Busy, Invalid };
struct RecipeIdentity {uint32_t id=0,revision=0;};
struct SelectionReceipt {uint32_t ticket=0;RecipeIdentity recipe{};SelectionResult result=SelectionResult::Invalid;bool manual=false;};
class ProfileSelection {
public:
    ProfileSelection()=default;
    ProfileSelection(const ProfileSelection&)=delete;
    ProfileSelection& operator=(const ProfileSelection&)=delete;
    ProfileResult submit(const ProfileLibrary& bank,uint32_t generation,uint32_t id,uint32_t revision,uint32_t& ticket){
        ticket=0;if(state_.load(std::memory_order_acquire)!=State::Empty)return ProfileResult::Busy;
        if(bank.generation()!=generation)return ProfileResult::Conflict;
        const auto* r=bank.find(id);if(!r)return ProfileResult::Missing;
        if(r->revision!=revision)return ProfileResult::Conflict;
        if(next_==UINT32_MAX)return ProfileResult::Exhausted;
        request_.stopArm=false;request_.recipe={id,revision};request_.program=r->program;request_.manual=false;request_.pressure=false;request_.temporary=false;publish(ticket);return ProfileResult::Ok;
    }
    ProfileResult submitTemporary(const Program& r,uint32_t revision,uint32_t& ticket){
        ticket=0;if(state_.load(std::memory_order_acquire)!=State::Empty)return ProfileResult::Busy;
        if(!revision)return ProfileResult::Invalid;
        if(next_==UINT32_MAX)return ProfileResult::Exhausted;
        request_.stopArm=false;request_.recipe={0,revision};request_.program=r;request_.manual=false;request_.pressure=false;request_.temporary=true;publish(ticket);return ProfileResult::Ok;
    }
    ProfileResult submitManual(float flow,float restriction,uint32_t& ticket){
        ticket=0;if(state_.load(std::memory_order_acquire)!=State::Empty)return ProfileResult::Busy;
        if(!std::isfinite(flow)||flow<0||!std::isfinite(restriction)||restriction<0)return ProfileResult::Invalid;
        if(next_==UINT32_MAX)return ProfileResult::Exhausted;
        request_.stopArm=false;request_.recipe={};request_.manual=true;request_.temporary=false;request_.pressure=false;request_.flow=flow;request_.restriction=restriction;publish(ticket);return ProfileResult::Ok;
    }
    ProfileResult submitManualPressure(float pressure,float flowLimit,uint32_t& ticket){
        ticket=0;if(state_.load(std::memory_order_acquire)!=State::Empty)return ProfileResult::Busy;
        if(!std::isfinite(pressure)||pressure<=0||!std::isfinite(flowLimit)||flowLimit<=0)return ProfileResult::Invalid;
        if(next_==UINT32_MAX)return ProfileResult::Exhausted;
        request_.stopArm=false;request_.recipe={};request_.manual=true;request_.temporary=false;request_.pressure=true;request_.flow=pressure;request_.restriction=flowLimit;publish(ticket);return ProfileResult::Ok;
    }
    // The service may select a next-shot stop condition, but never start a shot.
    // One outstanding request, bound to its admission time; no stale arming.
    ProfileResult submitStop(AutoStopMode mode,uint32_t value,uint64_t now,uint32_t& ticket){
        ticket=0;if(state_.load(std::memory_order_acquire)!=State::Empty)return ProfileResult::Busy;
        if((mode==AutoStopMode::None&&value)||(mode!=AutoStopMode::None&&(!value||(mode!=AutoStopMode::Time&&mode!=AutoStopMode::Volume))))return ProfileResult::Invalid;
        if(next_==UINT32_MAX)return ProfileResult::Exhausted;
        request_.stopArm=true;request_.mode=mode;request_.value=value;request_.created=now;publish(ticket);return ProfileResult::Ok;
    }
    // Controller only, immediately after reading physical switches. No automatic retry.
    bool consume(MachineShadow& machine,const MachineInput& input,uint64_t now=UINT64_MAX){
        if(state_.load(std::memory_order_acquire)!=State::Pending)return false;
        auto result=SelectionResult::Busy;
        if(input.rinse==RinseState::Disarmed&&machine.view().mode==MachineMode::Idle&&!input.brew&&!input.steam&&input.selection==Selection::None&&!input.stop&&!input.inputFault){
            const bool ok=request_.stopArm?(now!=UINT64_MAX&&now>=request_.created&&now-request_.created<=500000&&machine.armAutomaticStop(request_.mode,request_.value,input)):request_.manual?(request_.pressure?machine.selectManualPressure(request_.flow,request_.restriction):machine.selectManual(request_.flow,request_.restriction)):(request_.temporary?machine.loadTemporary(request_.program):machine.load(request_.program));
            result=ok?SelectionResult::Applied:SelectionResult::Invalid;
            if(ok&&!request_.stopArm)selected_=request_.recipe;
        }
        receipt_={request_.ticket,request_.stopArm?selected_:request_.recipe,result,request_.stopArm?machine.manualSelected():request_.manual};state_.store(State::Receipt,std::memory_order_release);return true;
    }
    // Service only. Receipt must be collected before publishing another request.
    bool take(SelectionReceipt& out){
        if(state_.load(std::memory_order_acquire)!=State::Receipt)return false;
        out=receipt_;state_.store(State::Empty,std::memory_order_release);return true;
    }
    // Trusted controller startup only, before a user selection can exist.
    bool loadStartup(MachineShadow& machine,const ProfileRecord& r){
        if(machine.view().mode!=MachineMode::Startup||selected_.id||state_.load(std::memory_order_acquire)!=State::Empty||!r.id||!r.revision||!machine.load(r.program))return false;
        selected_={r.id,r.revision};return true;
    }
    RecipeIdentity selected()const{return selected_;} // controller owner only
private:
    enum class State:uint32_t {Empty,Pending,Receipt};
    static_assert(std::atomic<State>::is_always_lock_free,"Require lock-free publication");
    struct Request {Program program{};RecipeIdentity recipe{};uint32_t ticket=0;float flow=0,restriction=0;bool manual=false,pressure=false,temporary=false,stopArm=false;AutoStopMode mode=AutoStopMode::None;uint32_t value=0;uint64_t created=0;};
    void publish(uint32_t& ticket){request_.ticket=++next_;ticket=next_;state_.store(State::Pending,std::memory_order_release);}
    std::atomic<State> state_{State::Empty};Request request_{};SelectionReceipt receipt_{};RecipeIdentity selected_{};uint32_t next_=0;
};
}
