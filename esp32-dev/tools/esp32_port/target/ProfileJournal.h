#pragma once
#include "ProfileLibrary.h"
#include "MachineShadow.h"
namespace gaggia::target {
// Single service owner; no flash I/O in controller/ISR. The caller must
// enforce exclusive storage ownership and actual electrical quiescence.
enum class SlotRead {Ok,Missing,Invalid,IoError};
enum class SlotMatch {Equal,Different,IoError};
enum class JournalResult {Ok,Empty,Unchanged,Busy,Unavailable,Corrupt,Conflict,IoError,VerifyFailed};
class ProfileJournal {
public:
    bool ready()const{return ready_;}
    bool uncertain()const{return uncertain_;}
    uint32_t durableGeneration()const{return generation_;}
    int activeSlot()const{return active_;}
    // Boot-only, prior to publishing any profile selection. A missing file is
    // different from an unreadable or corrupt one. Never auto-format.
    template<class Io> JournalResult boot(Io& io,ProfileLibrary& bank,bool outputsOff){
        if(!outputsOff||ready_)return JournalResult::Busy;
        Candidate a=inspect(io,0,bank),b=inspect(io,1,bank);
        if(a.status==SlotRead::IoError||b.status==SlotRead::IoError)return JournalResult::IoError;
        if(!a.valid&&!b.valid){
            if(a.status!=SlotRead::Missing||b.status!=SlotRead::Missing)return JournalResult::Corrupt;
            if(bank.generation()!=0||bank.count()!=0)return JournalResult::Conflict;
            ready_=true;active_=-1;generation_=0;return JournalResult::Empty;
        }
        if(a.valid&&b.valid&&a.generation==b.generation){
            // buffer still contains slot B; compare exact bytes, not only CRC.
            const auto m=io.matches(0,buffer_.data(),b.size);
            if(m==SlotMatch::IoError)return JournalResult::IoError;
            if(m!=SlotMatch::Equal)return JournalResult::Conflict;
        }
        const int pick=a.valid&&(!b.valid||a.generation>=b.generation)?0:1;
        const auto chosen=pick==0?a:b;
        const auto check=inspect(io,pick,bank);
        if(check.status==SlotRead::IoError)return JournalResult::IoError;
        if(!check.valid||check.generation!=chosen.generation||check.size!=chosen.size)return JournalResult::Corrupt;
        if(!bank.restore(buffer_.data(),check.size))return JournalResult::Corrupt;
        active_=pick;generation_=check.generation;ready_=true;return JournalResult::Ok;
    }
    // The view must come from the actual controller's granted Storage state,
    // not a remote request. The second proof is supplied by the hardware owner.
    template<class Io> JournalResult commit(Io& io,const ProfileLibrary& bank,const MachineView& view,bool outputsOff){
        if(!ready_)return JournalResult::Unavailable;
        if(view.mode!=MachineMode::Storage||view.grant.allowed||!outputsOff)return JournalResult::Busy;
        if(uncertain_)return JournalResult::Unavailable;
        if(bank.generation()<generation_)return JournalResult::Conflict;
        size_t n=0;if(!bank.encode(buffer_.data(),buffer_.size(),n))return JournalResult::Corrupt;
        if(active_>=0&&bank.generation()==generation_){
            const auto m=io.matches(active_,buffer_.data(),n);
            if(m!=SlotMatch::Equal)uncertain_=true;
            if(m==SlotMatch::IoError)return JournalResult::IoError;
            return m==SlotMatch::Equal?JournalResult::Unchanged:JournalResult::Conflict;
        }
        const int dest=active_==0?1:0;
        if(!io.write(dest,buffer_.data(),n)){uncertain_=true;return JournalResult::IoError;}
        const auto m=io.matches(dest,buffer_.data(),n);
        if(m!=SlotMatch::Equal){uncertain_=true;return m==SlotMatch::IoError?JournalResult::IoError:JournalResult::VerifyFailed;}
        active_=dest;generation_=bank.generation();return JournalResult::Ok;
    }
private:
    struct Candidate{SlotRead status=SlotRead::Invalid;bool valid=false;uint32_t generation=0;size_t size=0;};
    template<class Io> Candidate inspect(Io& io,int slot,const ProfileLibrary& bank){
        Candidate c;c.status=io.read(slot,buffer_.data(),buffer_.size(),c.size);
        if(c.status==SlotRead::Ok&&c.size<=buffer_.size())c.valid=bank.inspectImage(buffer_.data(),c.size,c.generation);
        return c;
    }
    std::array<uint8_t,ProfileLibrary::MaxImage> buffer_{};
    bool ready_=false,uncertain_=false;int active_=-1;uint32_t generation_=0;
};
// Prevent accidental reintroduction of an always-resident duplicate bank.
static_assert(sizeof(ProfileJournal)<=ProfileLibrary::MaxImage+64,"Profile journal workspace budget");
}
