#include "../../target/LocalEnrollmentJournal.h"
#include "../../target/ProfileSlotIo.h"
namespace gaggia::target {
JournalResult restoreLocalEnrollment(const StoredEnrollmentInput* initial,const BootStoragePermit& permit,EnrollmentPlaintext& out){
    ProfileSlotIo io("/littlefs/local-enrollment-a.bin","/littlefs/local-enrollment-b.bin");
    return LocalEnrollmentJournal::access(io,permit,initial,out);
}
JournalResult accessLocalEnrollment(const StoredEnrollmentInput* replacement,const MaintenanceStoragePermit& permit,EnrollmentPlaintext& out){
    ProfileSlotIo io("/littlefs/local-enrollment-a.bin","/littlefs/local-enrollment-b.bin");
    return LocalEnrollmentJournal::access(io,permit,replacement,out);
}
}
