#pragma once
#include "PersistenceOwner.h"
namespace gaggia::target {
enum class OperationalBootResult:uint8_t {Denied,AlreadyAttempted,StorageFailed,EnrollmentFailed,LaunchFailed,Started};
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
