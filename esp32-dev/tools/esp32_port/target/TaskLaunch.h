#pragma once
#include <atomic>
#include <cstdint>
namespace gaggia::target {
// Task-context only. One startup attempt per boot. No task can touch its
// peripheral until every required task has been created successfully.
// Callers choose the required composition; operational interfaces require all five tasks.
enum class LaunchState : uint32_t { Dormant, Creating, Running, Aborted };
class TaskLaunch {
public:
    bool begin(){auto expected=LaunchState::Dormant;return state_.compare_exchange_strong(expected,LaunchState::Creating);}
    bool finish(bool requiredCreated){auto expected=LaunchState::Creating;return state_.compare_exchange_strong(expected,requiredCreated?LaunchState::Running:LaunchState::Aborted)&&requiredCreated;}
    LaunchState state() const {return state_.load();}
    bool run()const{return state()==LaunchState::Running;}
private:std::atomic<LaunchState> state_{LaunchState::Dormant};
};
// Boot-local task initialization/exit evidence; updates occur at startup or
// termination, never at each control release. A running sensor worker with a
// failed transport remains able to publish invalid samples. Init success is
// not evidence of valid measurements or physical qualification.
enum class RuntimeRole:uint8_t {Pressure,Temperature,Controller,Display,Service};
struct TaskHealthSnapshot {uint8_t initialized=0,failed=0,exited=0;};
class TaskHealth {
public:
    void initialized(RuntimeRole role,bool ok){bits_.fetch_or(roleMask(role)<<(ok?0:5),std::memory_order_release);}
    void exited(RuntimeRole role){bits_.fetch_or(roleMask(role)<<10,std::memory_order_release);}
    TaskHealthSnapshot snapshot()const{const auto b=bits_.load(std::memory_order_acquire);return {uint8_t(b&31),uint8_t((b>>5)&31),uint8_t((b>>10)&31)};}
private:
    static uint32_t roleMask(RuntimeRole r){return 1u<<static_cast<unsigned>(r);}
    static_assert(std::atomic<uint32_t>::is_always_lock_free,"Require lock-free task health");
    std::atomic<uint32_t> bits_{0};
};
// A feed failure is treated as loss of runtime supervision, not a sensor
// failure. The caller withdraws its logical output grant before stopping.
template<class Feed,class Off> bool watchdogAfterCommit(bool committed,Feed&& feed,Off&& off){
    if(committed&&feed())return true;
    off();return false;
}
}
