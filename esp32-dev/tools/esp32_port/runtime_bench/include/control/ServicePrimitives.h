#pragma once
#include <cstdint>
#include <array>
namespace gaggia::control {
// Single owner, serialized event model for a bus worker. The worker must perform
// bounded I/O outside the control task. Never mark a timeout result fresh.
// Recovery explicitly requires proof that the old transaction is quiescent.
enum class TransferState { Idle, Pending, Failed };
struct TransferResult { bool accepted=false; uint64_t started=0; std::array<uint8_t,4> bytes{}; unsigned length=0; };
class Transfer {
public:
    bool begin(uint64_t now,uint64_t timeout,unsigned length) {
        if(state_!=TransferState::Idle||!timeout||now>UINT64_MAX-timeout||!length||length>4||id_==UINT64_MAX||now<last_)return false;
        ++id_; expected_=length; started_=last_=now; deadline_=now+timeout; state_=TransferState::Pending; return true;
    }
    void tick(uint64_t now) {
        if(now<last_){state_=TransferState::Failed;return;}
        last_=now;
        if(state_==TransferState::Pending&&now>=deadline_)state_=TransferState::Failed;
    }
    TransferResult complete(uint64_t now,uint64_t id,bool ok,std::array<uint8_t,4> bytes,unsigned length) {
        tick(now);
        if(state_!=TransferState::Pending||id!=id_)return {};
        if(!ok||length!=expected_){state_=TransferState::Failed;return {};}
        state_=TransferState::Idle;return {true,started_,bytes,length};
    }
    bool recover(uint64_t now,bool oldIoQuiescent) {
        if(state_!=TransferState::Failed||!oldIoQuiescent||now<last_)return false;
        last_=now;state_=TransferState::Idle;return true;
    }
    TransferState state()const{return state_;} uint64_t id()const{return id_;}
private:
    TransferState state_=TransferState::Idle;uint64_t id_=0,started_=0,deadline_=0,last_=0;unsigned expected_=0;
};
// Single owner arbiter, not a mutex or a physical interlock. Control must commit
// to an idle, deauthorized, independently confirmed safe state BEFORE granting
// flash access. All framework/background writers must also honor the protocol.
// No timeout releases ownership while a flash write might still be in flight.
enum class Access { Idle, Machine, Flash };
class StorageArbiter {
public:
    void requestSave(){savePending_=true;}
    bool beginMachine(){if(owner_!=Access::Idle)return false;owner_=Access::Machine;return true;}
    bool endMachine(bool outputsDeauthorized){if(owner_!=Access::Machine||!outputsDeauthorized)return false;owner_=Access::Idle;return true;}
    bool beginFlash(bool outputsDeauthorized,bool safeToSuspendControl,bool localStartPending){
        if(owner_!=Access::Idle||!savePending_||!outputsDeauthorized||!safeToSuspendControl||localStartPending)return false;
        owner_=Access::Flash;savePending_=false;return true;
    }
    bool endFlash(bool ioQuiescent,bool committed){if(owner_!=Access::Flash||!ioQuiescent)return false;owner_=Access::Idle;if(!committed)savePending_=true;return true;}
    Access owner()const{return owner_;} bool pending()const{return savePending_;}
private: Access owner_=Access::Idle;bool savePending_=false;
};
}
