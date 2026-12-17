#pragma once
#include <atomic>
#include <cstdint>
namespace gaggia::target {
// Task-context only. One startup attempt per boot. No task can touch its
// peripheral until every required task has been created successfully.
// The display is optional; a failed display creation cannot veto control.
enum class LaunchState : uint32_t { Dormant, Creating, Running, Aborted };
class TaskLaunch {
public:
    bool begin(){auto expected=LaunchState::Dormant;return state_.compare_exchange_strong(expected,LaunchState::Creating);}
    bool finish(bool requiredCreated){auto expected=LaunchState::Creating;return state_.compare_exchange_strong(expected,requiredCreated?LaunchState::Running:LaunchState::Aborted)&&requiredCreated;}
    LaunchState state() const {return state_.load();}
    bool run()const{return state()==LaunchState::Running;}
private:std::atomic<LaunchState> state_{LaunchState::Dormant};
};
// A feed failure is treated as loss of runtime supervision, not a sensor
// failure. The caller withdraws its logical output grant before stopping.
template<class Feed,class Off> bool watchdogAfterCommit(bool committed,Feed&& feed,Off&& off){
    if(committed&&feed())return true;
    off();return false;
}
}
