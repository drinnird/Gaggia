#pragma once
#include "PersistenceOwner.h"
namespace gaggia::target {
enum class OperationalBootResult:uint8_t {Denied,AlreadyAttempted,StorageFailed,EnrollmentFailed,LaunchFailed,Started};
// Native local machine control is independent of networking. A missing or
// damaged network journal disables networking, never creates credentials and
// never relaxes the separate machine configuration or calibration checks.
// Protected enrollment retains its existing empty-record behavior.
enum class NetworkBootDecision:uint8_t {Restore,Offline,Reject};
constexpr NetworkBootDecision networkBootDecision(JournalResult result,bool ordinary){
    if(result==JournalResult::Ok)return NetworkBootDecision::Restore;
    if(ordinary||result==JournalResult::Empty)return NetworkBootDecision::Offline;
    return NetworkBootDecision::Reject;
}
class OperationalBoot {
public:
    template<class Restore,class Enroll,class Launch,class Cleanup>
    OperationalBootResult start(const BootStoragePermit& permit,Restore&& restore,Enroll&& enroll,Launch&& launch,Cleanup&& cleanup){
        if(!permit.allowed())return OperationalBootResult::Denied;
        if(attempted_)return OperationalBootResult::AlreadyAttempted;
        attempted_=true;
        auto usable=[](JournalResult s){return s==JournalResult::Ok||s==JournalResult::Empty;};
        const auto r=restore();if(!usable(r.profiles)||!usable(r.settings)){cleanup();return OperationalBootResult::StorageFailed;}
        if(!enroll()){cleanup();return OperationalBootResult::EnrollmentFailed;}
        if(!launch()){cleanup();return OperationalBootResult::LaunchFailed;}
        return OperationalBootResult::Started;
    }
private:bool attempted_=false;
};
}
