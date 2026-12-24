#pragma once
// Ordinary local flash storage. CRC detects accidental corruption only; no
// encryption, device-key provisioning, authenticity or anti-rollback claim.
#include "ProtectedEnrollmentStore.h"
namespace gaggia::target {
class LocalEnrollmentJournal {
    static constexpr size_t Header=8,Size=Header+EnrollmentPlaintext::Size+4;
    struct Image {std::array<uint8_t,Size> bytes{};~Image(){volatile uint8_t* p=bytes.data();for(size_t i=0;i<bytes.size();++i)p[i]=0;}};
    struct Candidate {SlotRead status=SlotRead::Invalid;uint32_t sequence=0;bool valid=false;};
    static uint32_t get(const uint8_t* p){uint32_t v=0;for(unsigned i=0;i<4;++i)v|=uint32_t(p[i])<<(8*i);return v;}
    static void put(uint8_t* p,uint32_t v){for(unsigned i=0;i<4;++i)p[i]=uint8_t(v>>(8*i));}
    template<class Io> static Candidate inspect(Io& io,int slot,Image& image,StoredEnrollmentPayload& payload,bool allowHttpOnly){
        Candidate c{};size_t n=0;c.status=io.read(slot,image.bytes.data(),Size,n);auto* p=image.bytes.data();
        if(c.status!=SlotRead::Ok||n!=Size||get(p)!=0x314c4547u||!get(p+4)||get(p+Size-4)!=ProfileLibrary::checksum(p,Size-4))return c;
        StoredEnrollmentInput decoded{};c.valid=payload.decodeAuthenticated(p+Header,EnrollmentPlaintext::Size,true,decoded,allowHttpOnly);wipePasswordBytes(decoded.verifier.digest);wipePasswordBytes(decoded.verifier.salt);payload.wipe();
        if(c.valid)c.sequence=get(p+4);
        return c;
    }
public:
    template<class Io,class Permit> static JournalResult access(Io& io,const Permit& permit,const StoredEnrollmentInput* replacement,EnrollmentPlaintext& out,bool allowHttpOnly=false){
        out.wipe();if(!permit.allowed())return JournalResult::Busy;
        auto a=std::unique_ptr<Image>(new(std::nothrow) Image),b=std::unique_ptr<Image>(new(std::nothrow) Image);auto payload=std::unique_ptr<StoredEnrollmentPayload>(new(std::nothrow) StoredEnrollmentPayload);
        if(!a||!b||!payload)return JournalResult::Unavailable;
        const auto ca=inspect(io,0,*a,*payload,allowHttpOnly),cb=inspect(io,1,*b,*payload,allowHttpOnly);
        if(ca.status==SlotRead::IoError||cb.status==SlotRead::IoError)return JournalResult::IoError;
        if(ca.valid&&cb.valid&&ca.sequence==cb.sequence&&a->bytes!=b->bytes)return JournalResult::Conflict;
        const int active=ca.valid&&(!cb.valid||ca.sequence>=cb.sequence)?0:cb.valid?1:-1;
        if(active<0&&(ca.status!=SlotRead::Missing||cb.status!=SlotRead::Missing))return JournalResult::Corrupt;
        const uint32_t seq=active==0?ca.sequence:active==1?cb.sequence:0;
        if(!replacement){if(active<0)return JournalResult::Empty;const auto& image=active==0?*a:*b;std::memcpy(out.data(),image.bytes.data()+Header,out.Size);return JournalResult::Ok;}
        if(seq==UINT32_MAX)return JournalResult::Conflict;
        if(!payload->encode(*replacement,allowHttpOnly))return JournalResult::Corrupt;
        const int dest=active==0?1:0;auto& image=dest==0?*a:*b;auto* p=image.bytes.data();put(p,0x314c4547u);put(p+4,seq+1);std::memcpy(p+Header,payload->data(),out.Size);put(p+Size-4,ProfileLibrary::checksum(p,Size-4));payload->wipe();
        if(!io.write(dest,p,Size))return JournalResult::IoError;
        if(io.matches(dest,p,Size)!=SlotMatch::Equal)return JournalResult::VerifyFailed;
        std::memcpy(out.data(),p+Header,out.Size);return JournalResult::Ok;
    }
};
}
