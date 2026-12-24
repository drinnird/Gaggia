#include "EnrollmentTransaction.h"
#include "ProfileSlotIo.h"
#include "WebTestFixtures.h"
#include <fstream>
#include <iterator>
#include <vector>
using namespace gaggia::target;
struct HostGcm {
    static bool seal(const uint8_t* key,const uint8_t* iv,const uint8_t* aad,size_t an,const uint8_t* plain,size_t n,uint8_t* cipher,uint8_t* tag){
        auto* c=EVP_CIPHER_CTX_new();int len=0,fin=0;
        bool ok=c&&EVP_EncryptInit_ex(c,EVP_aes_256_gcm(),nullptr,key,iv)==1&&EVP_EncryptUpdate(c,nullptr,&len,aad,int(an))==1&&EVP_EncryptUpdate(c,cipher,&len,plain,int(n))==1&&len==int(n)&&EVP_EncryptFinal_ex(c,cipher+len,&fin)==1&&!fin&&EVP_CIPHER_CTX_ctrl(c,EVP_CTRL_GCM_GET_TAG,16,tag)==1;
        EVP_CIPHER_CTX_free(c);return ok;
    }
    static bool open(const uint8_t* key,const uint8_t* iv,const uint8_t* aad,size_t an,const uint8_t* cipher,size_t n,const uint8_t* tag,uint8_t* plain){
        auto* c=EVP_CIPHER_CTX_new();int len=0,fin=0;
        bool ok=c&&EVP_DecryptInit_ex(c,EVP_aes_256_gcm(),nullptr,key,iv)==1&&EVP_DecryptUpdate(c,nullptr,&len,aad,int(an))==1&&EVP_DecryptUpdate(c,plain,&len,cipher,int(n))==1&&len==int(n)&&EVP_CIPHER_CTX_ctrl(c,EVP_CTRL_GCM_SET_TAG,16,const_cast<uint8_t*>(tag))==1&&EVP_DecryptFinal_ex(c,plain+len,&fin)==1&&!fin;
        EVP_CIPHER_CTX_free(c);return ok;
    }
};
// Host-only provider fixture. Real key storage, physical inhibit and durable
// monotonic counters must come from the separately reviewed local owner.
struct TrustedFixture {
    std::array<uint8_t,32> secret{};std::array<uint8_t,16> device{};uint64_t active=0,burned=0;bool inhibited=true,denyPublish=false,badParity=false;
    TrustedFixture(){secret.fill(0x41);device.fill(0x91);}
    static bool held(void* p){return static_cast<TrustedFixture*>(p)->inhibited;}
    static bool current(void* p,EnrollmentBootAccess& a){auto& f=*static_cast<TrustedFixture*>(p);a={f.secret.data(),f.device,f.active,false};return true;}
    static bool reserve(void* p,uint64_t old,uint64_t& next){auto& f=*static_cast<TrustedFixture*>(p);if(old!=f.active)return false;next=++f.burned;if(old&&((old^next)&1)==0&&!f.badParity)next=++f.burned;return true;}
    static bool publish(void* p,uint64_t old,uint64_t next){auto& f=*static_cast<TrustedFixture*>(p);if(f.denyPublish||old!=f.active||next!=f.burned)return false;f.active=next;return true;}
    EnrollmentAuthority authority(){return {this,held,current,reserve,publish};}
};
static void transactionalEnrollment(const char* dir,const StoredEnrollmentInput& original){
    using R=JournalResult;const std::string a=std::string(dir)+"/transaction-a",b=std::string(dir)+"/transaction-b";ProfileSlotIo io(a.c_str(),b.c_str());TrustedFixture f;auto owner=f.authority();
    BootStoragePermit boot{true,true,true};MaintenanceStoragePermit maintenance{true,true,true,{}};maintenance.view.mode=MachineMode::Storage;
    EnrollmentPlaintext out;StoredEnrollmentPayload decode;StoredEnrollmentInput read{};
    assert(readEnrollment<HostGcm>(io,owner,boot,out)==R::Empty);
    auto identity=original;identity.ssid={};identity.wifiPassword={};identity.offline=true;
    f.inhibited=false;assert(changeEnrollment<HostGcm>(io,owner,boot,&identity,false,out)==R::Busy&&!f.active&&!f.burned);f.inhibited=true;
    assert(changeEnrollment<HostGcm>(io,owner,boot,&identity,false,out)==R::Ok&&f.active==1);
    assert(readEnrollment<HostGcm>(io,owner,boot,out)==R::Ok&&decode.decodeAuthenticated(out.data(),out.Size,true,read)&&read.offline&&read.ssid.empty()&&read.wifiPassword.empty()&&read.verifier.digest==original.verifier.digest);
    f.denyPublish=true;assert(changeEnrollment<HostGcm>(io,owner,maintenance,&original,false,out)==R::VerifyFailed&&f.active==1&&f.burned==2);
    for(size_t i=0;i<out.Size;++i)assert(!out.data()[i]);
    assert(readEnrollment<HostGcm>(io,owner,boot,out)==R::Ok&&decode.decodeAuthenticated(out.data(),out.Size,true,read)&&read.offline);
    f.denyPublish=false;f.badParity=true;assert(changeEnrollment<HostGcm>(io,owner,maintenance,&original,false,out)==R::Conflict&&f.active==1&&f.burned==3);f.badParity=false;
    assert(changeEnrollment<HostGcm>(io,owner,maintenance,&original,false,out)==R::Ok&&f.active==4);
    assert(readEnrollment<HostGcm>(io,owner,boot,out)==R::Ok&&decode.decodeAuthenticated(out.data(),out.Size,true,read)&&!read.offline&&read.ssid==original.ssid&&read.wifiPassword==original.wifiPassword);
    auto invalid=identity;invalid.wifiPassword="not-empty";assert(changeEnrollment<HostGcm>(io,owner,maintenance,&invalid,false,out)==R::Corrupt&&f.active==4);
    // Forget preserves the TLS identity and verifier, with no router secret.
    assert(changeEnrollment<HostGcm>(io,owner,maintenance,&identity,false,out)==R::Ok&&f.active==5);
    assert(readEnrollment<HostGcm>(io,owner,boot,out)==R::Ok&&decode.decodeAuthenticated(out.data(),out.Size,true,read)&&read.offline&&read.verifier.digest==original.verifier.digest);
    // An explicitly authenticated full reset is distinct from corruption.
    assert(changeEnrollment<HostGcm>(io,owner,maintenance,nullptr,true,out)==R::Empty&&f.active==6);
    assert(readEnrollment<HostGcm>(io,owner,boot,out)==R::Empty);assert(::unlink(a.c_str())==0);
    assert(readEnrollment<HostGcm>(io,owner,boot,out)==R::Unavailable);
    std::cout<<"PASS: protected commissioning transaction: offline identity, inhibited save, failed publication recovery, no active-slot overwrite, never reused generation, first connection, reconnect, forget, authenticated full reset, missing record rejection. Host authority fixture only.\n";
}
int main(int argc,char** argv){assert(argc==2);using Store=ProtectedEnrollmentStore<HostGcm>;using R=JournalResult;
    const std::string a=std::string(argv[1])+"/sealed-a",b=std::string(argv[1])+"/sealed-b";ProfileSlotIo io(a.c_str(),b.c_str());
    const BootStoragePermit permit{true,true,true};std::array<uint8_t,32> secret{};secret.fill(0x89); // host fixture only
    PasswordRecord verifier{PasswordRecord::Version,rounds,{},{}};verifier.salt.fill(0x42);verifier.digest=reference(password,verifier.salt,rounds);
    const uint8_t der[]{0x30,1,0};StoredEnrollmentInput saved{"test-network","test-passphrase",der,sizeof der,der,sizeof der,verifier};
    ProtectedEnrollmentBootInput in{};in.access.key=secret.data();in.access.device.fill(0xa1);in.access.generation=1;in.access.freshReservation=true;in.replacement=&saved;
    EnrollmentPlaintext plain;assert(Store::boot(io,in,{},plain)==R::Busy);assert(Store::boot(io,in,permit,plain)==R::Ok);
    std::ifstream file(b,std::ios::binary);std::vector<uint8_t> ciphertext((std::istreambuf_iterator<char>(file)),{});assert(ciphertext.size()==Store::Size);assert(std::search(ciphertext.begin(),ciphertext.end(),saved.wifiPassword.begin(),saved.wifiPassword.end())==ciphertext.end());
    assert(Store::boot(io,in,permit,plain)==R::Conflict);
    auto read=in;read.access.freshReservation=false;read.replacement=nullptr;assert(Store::boot(io,read,permit,plain)==R::Ok);
    StoredEnrollmentPayload decode;StoredEnrollmentInput result{};assert(decode.decodeAuthenticated(plain.data(),plain.Size,true,result)&&result.ssid==saved.ssid&&result.wifiPassword==saved.wifiPassword&&result.verifier.digest==verifier.digest);
    auto wrong=secret;wrong[0]^=1;auto denied=read;denied.access.key=wrong.data();assert(Store::boot(io,denied,permit,plain)==R::Corrupt);for(size_t i=0;i<plain.Size;++i)assert(!plain.data()[i]);
    denied=read;denied.access.device[0]^=1;assert(Store::boot(io,denied,permit,plain)==R::Corrupt);
    for(size_t i:{size_t(0),size_t(4),size_t(12),Store::Header,Store::Size-1}){auto bad=ciphertext;bad[i]^=1;assert(io.write(1,bad.data(),bad.size()));assert(Store::boot(io,read,permit,plain)==R::Corrupt);}
    assert(io.write(1,ciphertext.data(),ciphertext.size()));in.access.generation=2;saved.wifiPassword="different-password";assert(Store::boot(io,in,permit,plain)==R::Ok);
    read.access.generation=2;assert(Store::boot(io,read,permit,plain)==R::Ok);assert(decode.decodeAuthenticated(plain.data(),plain.Size,true,result)&&result.wifiPassword==saved.wifiPassword);
    // Replaying the earlier valid authenticated file in the new slot is rejected.
    assert(io.write(0,ciphertext.data(),ciphertext.size()));assert(Store::boot(io,read,permit,plain)==R::Corrupt);in.access.generation=3;assert(Store::boot(io,in,permit,plain)==R::Ok); // recover using a NEW external reservation, never reuse 2
    transactionalEnrollment(argv[1],saved);
    std::cout<<"PASS: encrypted enrollment POSIX write/readback, AES-GCM tag authentication, exact device/generation, wrong key and modified record rejection, plaintext wipe. Host OpenSSL; no hardware key/counter evidence.\n";
}
