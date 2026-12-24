#pragma once
#include "ProtectedEnrollmentStore.h"
#include <type_traits>
namespace gaggia::target {
// Provider is owned by a trusted LOCAL commissioning implementation. Key and
// context must remain valid for the entire boot/service lifetime. Generation 0
// means never provisioned, not a disk read failure. Reserve burns a generation
// durably before returning; publish atomically advances the active generation.
// Both must survive reset and power loss; neither can be a LittleFS counter.
struct EnrollmentAuthority {
    void* context=nullptr;
    bool (*held)(void*)=nullptr;
    bool (*current)(void*,EnrollmentBootAccess&)=nullptr;
    bool (*reserve)(void*,uint64_t,uint64_t&)=nullptr;
    bool (*publish)(void*,uint64_t,uint64_t)=nullptr;
    bool valid()const{return held&&current&&reserve&&publish;}
};
inline bool enrollmentIdentityValid(const EnrollmentBootAccess& a){auto copy=a;copy.generation=1;return copy.valid()&&!a.freshReservation;}
inline bool sameEnrollmentIdentity(const EnrollmentBootAccess& a,const EnrollmentBootAccess& b){return enrollmentIdentityValid(a)&&enrollmentIdentityValid(b)&&a.device==b.device&&std::memcmp(a.key,b.key,32)==0;}
// Same owner as filesystem transactions. Reserve an inactive slot and publish
// only after authenticated readback. On failure the old active slot is intact;
// reservations may be skipped, never reused. Provider must never publish a
// generation from a different transaction or advance on a failed write.
template<class Crypto,class Io,class Permit>
JournalResult changeEnrollment(Io& io,const EnrollmentAuthority& owner,const Permit& permit,const StoredEnrollmentInput* replacement,bool forget,EnrollmentPlaintext& out){
    out.wipe();if(!owner.valid()||!permit.allowed()||!owner.held(owner.context)||bool(replacement)==forget)return JournalResult::Busy;
    if(replacement&&!validStoredEnrollment(*replacement))return JournalResult::Corrupt;
    EnrollmentBootAccess old{};if(!owner.current(owner.context,old)||!enrollmentIdentityValid(old))return JournalResult::Unavailable;
    uint64_t gen=0;if(!owner.reserve(owner.context,old.generation,gen)||gen<=old.generation||(old.generation&&((gen^old.generation)&1u)==0))return JournalResult::Conflict;
    if(!owner.held(owner.context))return JournalResult::Busy;
    auto next=old;next.generation=gen;next.freshReservation=true;
    const ProtectedEnrollmentBootInput input{next,replacement,forget};
    const auto result=[&](){if constexpr(std::is_same_v<Permit,BootStoragePermit>)return ProtectedEnrollmentStore<Crypto>::boot(io,input,permit,out);else return ProtectedEnrollmentStore<Crypto>::maintenance(io,input,permit,out);}();
    if(result!=(forget?JournalResult::Empty:JournalResult::Ok)||!owner.held(owner.context)){out.wipe();return result==(forget?JournalResult::Empty:JournalResult::Ok)?JournalResult::Busy:result;}
    // A failed/ambiguous publication is NOT a success. Re-read the authority;
    // only the exact committed generation may be reported durable.
    if(!owner.publish(owner.context,old.generation,gen)){out.wipe();return JournalResult::VerifyFailed;}
    EnrollmentBootAccess confirmed{};
    if(!owner.current(owner.context,confirmed)||!sameEnrollmentIdentity(old,confirmed)||confirmed.generation!=gen||!owner.held(owner.context)){out.wipe();return JournalResult::VerifyFailed;}
    return result;
}
template<class Crypto,class Io,class Permit>
JournalResult readEnrollment(Io& io,const EnrollmentAuthority& owner,const Permit& permit,EnrollmentPlaintext& out){
    out.wipe();EnrollmentBootAccess current{};
    if(!owner.valid()||!permit.allowed()||!owner.held(owner.context)||!owner.current(owner.context,current)||!enrollmentIdentityValid(current))return JournalResult::Busy;
    if(!current.generation)return owner.held(owner.context)?JournalResult::Empty:JournalResult::Busy;
    const ProtectedEnrollmentBootInput input{current,nullptr,false};
    const auto result=[&](){if constexpr(std::is_same_v<Permit,BootStoragePermit>)return ProtectedEnrollmentStore<Crypto>::boot(io,input,permit,out);else return ProtectedEnrollmentStore<Crypto>::maintenance(io,input,permit,out);}();
    if(!owner.held(owner.context)){out.wipe();return JournalResult::Busy;}return result;
}
enum class WifiSaveState:uint8_t {Unavailable,Idle,PendingSave,PendingForget,Saved,Forgotten,Failed};
inline const char* wifiSaveLabel(WifiSaveState s){switch(s){case WifiSaveState::Unavailable:return "Storage unavailable";case WifiSaveState::Idle:return "No pending Wi-Fi save";case WifiSaveState::PendingSave:return "Awaiting idle save";case WifiSaveState::PendingForget:return "Awaiting idle forget";case WifiSaveState::Saved:return "Network saved";case WifiSaveState::Forgotten:return "Network forgotten";case WifiSaveState::Failed:return "Wi-Fi save failed";}return "Unavailable";}
}
