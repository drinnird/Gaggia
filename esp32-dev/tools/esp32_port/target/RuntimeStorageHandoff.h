#pragma once
// Single service producer / single controller consumer. The handoff is NOT
// electrical isolation. Native PCBv3a operation withdraws output grants and
// uses the existing protection architecture; external authority is retained
// only for historical diagnostic paths. Actual flash/cache-off behavior must
// still be qualified on the target.
#include "PersistenceOwner.h"
#include <atomic>
namespace gaggia::target {
struct RuntimeStorageAuthority {
    void* context=nullptr;
    bool (*requested)(void*)=nullptr; // explicit LOCAL maintenance request
    bool (*held)(void*)=nullptr;      // independently sensed inhibit, not GPIO demand
    void (*completed)(void*,bool)=nullptr; // receipt only; not permission to energize
    bool valid()const{return requested&&held&&completed;}
};
enum class StorageHandoffState:uint32_t {Idle,Requested,CancelRequested,Active,Done,Failed,FinishedOk,FinishedFailed};
class RuntimeStorageHandoff {
public:
    StorageHandoffState state()const{return state_.load(std::memory_order_acquire);}
    bool request(bool startupPressure=false){if(state()!=StorageHandoffState::Idle)return false;pressureAppliedAt_=0;startupPressure_.store(startupPressure,std::memory_order_relaxed);return exchange(StorageHandoffState::Idle,StorageHandoffState::Requested);}
    bool startupPressure()const{return startupPressure_.load(std::memory_order_acquire);}
    bool cancel(){return exchange(StorageHandoffState::Requested,StorageHandoffState::CancelRequested);}
    bool requested()const{return state()==StorageHandoffState::Requested;}
    // Controller calls ONLY after physical demand withdrawal and actual
    // MachineShadow::beginStorage. A cancellation may race this transition.
    bool entered(){return exchange(StorageHandoffState::Requested,StorageHandoffState::Active);}
    // Service calls after ALL synchronous I/O returned, never while writing.
    bool complete(bool ok,uint64_t pressureAppliedAt=0){if(state()!=StorageHandoffState::Active)return false;pressureAppliedAt_=ok?pressureAppliedAt:0;return exchange(StorageHandoffState::Active,ok?StorageHandoffState::Done:StorageHandoffState::Failed);}
    // Controller reads only after observing Done. The service cannot clear or
    // reuse the handoff until the controller acknowledges that state.
    uint64_t pressureAppliedAt()const{return pressureAppliedAt_;}
    // Controller calls after endStorage (or after confirming never entered).
    bool acknowledge(bool safe){auto s=state();if(s!=StorageHandoffState::Done&&s!=StorageHandoffState::Failed&&s!=StorageHandoffState::CancelRequested)return false;return exchange(s,safe&&s==StorageHandoffState::Done?StorageHandoffState::FinishedOk:StorageHandoffState::FinishedFailed);}
    bool clear(){auto s=state();return (s==StorageHandoffState::FinishedOk||s==StorageHandoffState::FinishedFailed)&&exchange(s,StorageHandoffState::Idle);}
private:
    bool exchange(StorageHandoffState from,StorageHandoffState to){return state_.compare_exchange_strong(from,to,std::memory_order_acq_rel);}
    static_assert(std::atomic<StorageHandoffState>::is_always_lock_free);
    uint64_t pressureAppliedAt_=0;std::atomic<uint32_t> startupPressure_{false};
    std::atomic<StorageHandoffState> state_{StorageHandoffState::Idle};
};
}
