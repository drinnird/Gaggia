// Local prelaunch protected enrollment store. No key or monotonic counter is
// generated or persisted here. No HTTP/UI entry, no plaintext filesystem write.
#include <mbedtls/gcm.h>
#include "../../target/EnrollmentTransaction.h"
#include "../../target/ProfileSlotIo.h"
namespace gaggia::target {
namespace {
class EspEnrollmentGcm {
public:
    static bool seal(const uint8_t* key,const uint8_t* nonce,const uint8_t* aad,size_t aadSize,const uint8_t* plain,size_t n,uint8_t* cipher,uint8_t* tag){
        mbedtls_gcm_context ctx;mbedtls_gcm_init(&ctx);
        const bool ok=mbedtls_gcm_setkey(&ctx,MBEDTLS_CIPHER_ID_AES,key,256)==0&&mbedtls_gcm_crypt_and_tag(&ctx,MBEDTLS_GCM_ENCRYPT,n,nonce,12,aad,aadSize,plain,cipher,16,tag)==0;
        mbedtls_gcm_free(&ctx);return ok;
    }
    static bool open(const uint8_t* key,const uint8_t* nonce,const uint8_t* aad,size_t aadSize,const uint8_t* cipher,size_t n,const uint8_t* tag,uint8_t* plain){
        mbedtls_gcm_context ctx;mbedtls_gcm_init(&ctx);
        const bool ok=mbedtls_gcm_setkey(&ctx,MBEDTLS_CIPHER_ID_AES,key,256)==0&&mbedtls_gcm_auth_decrypt(&ctx,n,nonce,12,aad,aadSize,tag,16,cipher,plain)==0;
        mbedtls_gcm_free(&ctx);return ok;
    }
};
}
JournalResult restoreProtectedEnrollment(const ProtectedEnrollmentBootInput& input,const BootStoragePermit& permit,EnrollmentPlaintext& out){
    ProfileSlotIo io("/littlefs/enrollment-a.enc","/littlefs/enrollment-b.enc");
    return ProtectedEnrollmentStore<EspEnrollmentGcm>::boot(io,input,permit,out);
}
// All these functions are synchronous; caller is the trusted prelaunch or
// inhibited service owner. Paths and crypto are shared with existing store.
JournalResult restoreCommissionedEnrollment(const EnrollmentAuthority& authority,const StoredEnrollmentInput* initial,const BootStoragePermit& permit,EnrollmentPlaintext& out){
    ProfileSlotIo io("/littlefs/enrollment-a.enc","/littlefs/enrollment-b.enc");
    return initial?changeEnrollment<EspEnrollmentGcm>(io,authority,permit,initial,false,out):readEnrollment<EspEnrollmentGcm>(io,authority,permit,out);
}
JournalResult readCommissionedEnrollment(const EnrollmentAuthority& authority,const MaintenanceStoragePermit& permit,EnrollmentPlaintext& out){
    ProfileSlotIo io("/littlefs/enrollment-a.enc","/littlefs/enrollment-b.enc");return readEnrollment<EspEnrollmentGcm>(io,authority,permit,out);
}
JournalResult writeCommissionedEnrollment(const EnrollmentAuthority& authority,const StoredEnrollmentInput* replacement,bool forget,const MaintenanceStoragePermit& permit,EnrollmentPlaintext& out){
    ProfileSlotIo io("/littlefs/enrollment-a.enc","/littlefs/enrollment-b.enc");return changeEnrollment<EspEnrollmentGcm>(io,authority,permit,replacement,forget,out);
}
}
