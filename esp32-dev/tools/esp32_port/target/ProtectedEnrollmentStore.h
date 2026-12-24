#pragma once
// Authenticated encrypted enrollment image. The trusted local owner supplies
// a unique device key and exact, independently protected generation. Reserving
// generations, hardware key storage and secure boot are OUTSIDE this class.
// Never use a flash-stored counter/key or a compiled default key in production.
#include "StoredEnrollment.h"
#include "PersistenceOwner.h"
#include <memory>
#include <new>
namespace gaggia::target {
struct EnrollmentBootAccess {
    const uint8_t* key=nullptr; // exactly 32 bytes from protected local owner
    std::array<uint8_t,16> device{}; // stable, independently supplied device binding
    uint64_t generation=0; // exact trusted generation, NOT from disk
    bool freshReservation=false; // true only for a never-before-used generation
    bool valid()const{if(!key||!generation)return false;uint8_t a=0,b=0;for(auto v:device)a|=v;for(size_t i=0;i<32;++i)b|=key[i];return a&&b;}
};
struct ProtectedEnrollmentBootInput {
    EnrollmentBootAccess access{};
    const StoredEnrollmentInput* replacement=nullptr; // local commissioning only
    bool forget=false; // authenticated all-zero tombstone, not a missing file
};
class EnrollmentPlaintext {
public:
    EnrollmentPlaintext()=default;
    EnrollmentPlaintext(const EnrollmentPlaintext&)=delete;EnrollmentPlaintext& operator=(const EnrollmentPlaintext&)=delete;
    ~EnrollmentPlaintext(){wipe();}
    uint8_t* data(){return bytes_.data();}const uint8_t* data()const{return bytes_.data();}
    static constexpr size_t Size=StoredEnrollmentPayload::Size;
    void wipe(){volatile uint8_t* p=bytes_.data();for(size_t i=0;i<bytes_.size();++i)p[i]=0;}
private:std::array<uint8_t,Size> bytes_{};
};
// Crypto adapter uses standard AES-256-GCM, 96-bit nonce, full 128-bit tag.
// Header (magic, generation, device) is authenticated as associated data.
// Nonce is domain prefix + independently reserved 64-bit generation; the
// owner MUST ensure per-device key uniqueness and no generation reuse even
// after a crash. Exact expected generation rejects replay of older records.
template<class Crypto> class ProtectedEnrollmentStore {
public:
    static constexpr size_t Header=28,Tag=16,Size=Header+EnrollmentPlaintext::Size+Tag;
    using Image=std::array<uint8_t,Size>;
    template<class Io> static JournalResult boot(Io& io,const ProtectedEnrollmentBootInput& input,const BootStoragePermit& permit,EnrollmentPlaintext& out){return access(io,input,permit,out);}
    template<class Io> static JournalResult maintenance(Io& io,const ProtectedEnrollmentBootInput& input,const MaintenanceStoragePermit& permit,EnrollmentPlaintext& out){return access(io,input,permit,out);}
private:
    template<class Io,class Permit> static JournalResult access(Io& io,const ProtectedEnrollmentBootInput& input,const Permit& permit,EnrollmentPlaintext& out){
        out.wipe();const auto& a=input.access;
        const bool writing=input.replacement||input.forget;
        if(!permit.allowed()||!a.valid()||a.freshReservation!=writing||(input.replacement&&input.forget))return JournalResult::Busy;
        std::unique_ptr<Image> image(new(std::nothrow) Image{});if(!image)return JournalResult::Unavailable;
        const int slot=int(a.generation&1u);
        if(writing){
            // Refuse visible equal/newer generations even when the caller
            // claims reservation; the external monotonic owner is authoritative.
            for(int i=0;i<2;++i){size_t n=0;auto r=io.read(i,image->data(),image->size(),n);if(r==SlotRead::IoError)return JournalResult::IoError;
                if(r==SlotRead::Ok&&n>=Header&&magic(image->data())&&get64(image->data()+4)>=a.generation)return JournalResult::Conflict;}
            std::unique_ptr<StoredEnrollmentPayload> p(new(std::nothrow) StoredEnrollmentPayload);
            if(!p||(input.replacement&&!p->encode(*input.replacement)))return JournalResult::Corrupt;
            image->fill(0);makeHeader(*image,a);const auto iv=nonce(a.generation);
            if(!Crypto::seal(a.key,iv.data(),image->data(),Header,p->data(),EnrollmentPlaintext::Size,image->data()+Header,image->data()+Header+EnrollmentPlaintext::Size))return JournalResult::Unavailable;
            p->wipe();p.reset();
            if(!io.write(slot,image->data(),image->size()))return JournalResult::IoError;
            if(io.matches(slot,image->data(),image->size())!=SlotMatch::Equal)return JournalResult::VerifyFailed;
        }
        // Always reread and authenticate the actual record before returning.
        size_t n=0;auto r=io.read(slot,image->data(),image->size(),n);
        if(r==SlotRead::Missing)return JournalResult::Unavailable;
        if(r==SlotRead::IoError)return JournalResult::IoError;
        if(r!=SlotRead::Ok||n!=Size||!magic(image->data())||get64(image->data()+4)!=a.generation||std::memcmp(image->data()+12,a.device.data(),a.device.size()))return JournalResult::Corrupt;
        const auto iv=nonce(a.generation);
        if(!Crypto::open(a.key,iv.data(),image->data(),Header,image->data()+Header,EnrollmentPlaintext::Size,image->data()+Header+EnrollmentPlaintext::Size,out.data())){out.wipe();return JournalResult::Corrupt;}
        // An authenticated all-zero payload denotes deliberate forget. Missing,
        // corrupt or replayed ciphertext never means an unconfigured machine.
        uint8_t nonzero=0;for(size_t i=0;i<out.Size;++i)nonzero|=out.data()[i];
        if(!nonzero)return JournalResult::Empty;
        std::unique_ptr<StoredEnrollmentPayload> check(new(std::nothrow) StoredEnrollmentPayload);StoredEnrollmentInput decoded{};
        const bool valid=check&&check->decodeAuthenticated(out.data(),out.Size,true,decoded);
        wipePasswordBytes(decoded.verifier.digest);wipePasswordBytes(decoded.verifier.salt);
        if(!valid){out.wipe();return JournalResult::Corrupt;}
        return JournalResult::Ok;
    }
private:
    static bool magic(const uint8_t* p){return p[0]=='G'&&p[1]=='E'&&p[2]=='S'&&p[3]==1;}
    static void put64(uint8_t* p,uint64_t v){for(unsigned i=0;i<8;++i)p[i]=uint8_t(v>>(8*i));}
    static uint64_t get64(const uint8_t* p){uint64_t v=0;for(unsigned i=0;i<8;++i)v|=uint64_t(p[i])<<(8*i);return v;}
    static void makeHeader(Image& x,const EnrollmentBootAccess& a){x[0]='G';x[1]='E';x[2]='S';x[3]=1;put64(x.data()+4,a.generation);std::copy(a.device.begin(),a.device.end(),x.begin()+12);}
    static std::array<uint8_t,12> nonce(uint64_t gen){std::array<uint8_t,12> x{'G','E','S',1};put64(x.data()+4,gen);return x;}
};
}
