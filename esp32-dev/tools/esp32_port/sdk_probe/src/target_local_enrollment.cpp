#include "../../target/LocalEnrollmentJournal.h"
#include "../../target/ProfileSlotIo.h"
namespace gaggia::target {
#if defined(GAGGIA_OPERATIONAL_HTTP)
constexpr bool NativeHttpRecord=true;
#else
constexpr bool NativeHttpRecord=false;
#endif
JournalResult restoreLocalEnrollment(const StoredEnrollmentInput* initial,const BootStoragePermit& permit,EnrollmentPlaintext& out){
    ProfileSlotIo io("/littlefs/local-enrollment-a.bin","/littlefs/local-enrollment-b.bin");
    return LocalEnrollmentJournal::access(io,permit,initial,out,NativeHttpRecord);
}
JournalResult accessLocalEnrollment(const StoredEnrollmentInput* replacement,const MaintenanceStoragePermit& permit,EnrollmentPlaintext& out){
    ProfileSlotIo io("/littlefs/local-enrollment-a.bin","/littlefs/local-enrollment-b.bin");
    return LocalEnrollmentJournal::access(io,permit,replacement,out,NativeHttpRecord);
}
}
