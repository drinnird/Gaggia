#pragma once
// Service-owner durable preferences, never an arm or actuator command.
// Use separate trusted A/B paths and the existing maintenance storage permit.
#include "PersistenceOwner.h"
namespace gaggia::target {
struct StopTargetValues {uint32_t weightG=40,volumeMl=60,seconds=30;};
using StopPreferences=StopTargetValues;
inline bool operator==(StopTargetValues a,StopTargetValues b){return a.weightG==b.weightG&&a.volumeMl==b.volumeMl&&a.seconds==b.seconds;}
struct StopPreferenceLimits {uint32_t weightG=0,volumeMl=0,seconds=0;};
class StopTargetJournal {
public:
    static constexpr size_t ImageSize=24;
    static bool valid(StopTargetValues v,StopPreferenceLimits l){return v.weightG&&v.weightG<=l.weightG&&v.volumeMl&&v.volumeMl<=l.volumeMl&&v.seconds&&v.seconds<=l.seconds;}
    bool ready()const{return ready_;} bool uncertain()const{return uncertain_;}
    uint32_t sequence()const{return seq_;} int activeSlot()const{return active_;}
    StopTargetValues value()const{return value_;}
    template<class Io> JournalResult boot(Io& io,StopPreferenceLimits limits,StopTargetValues defaults,const BootStoragePermit& permit){
        if(!permit.allowed()||ready_)return JournalResult::Busy;
        if(!valid(defaults,limits))return JournalResult::Corrupt;
        auto a=inspect(io,0,limits),b=inspect(io,1,limits);
        if(a.status==SlotRead::IoError||b.status==SlotRead::IoError)return JournalResult::IoError;
        if(!a.valid&&!b.valid){
            if(a.status!=SlotRead::Missing||b.status!=SlotRead::Missing)return JournalResult::Corrupt;
            limits_=limits;value_=defaults;ready_=true;return JournalResult::Empty;
        }
        if(a.valid&&b.valid&&a.seq==b.seq&&!(a.value==b.value))return JournalResult::Conflict;
        active_=a.valid&&(!b.valid||a.seq>=b.seq)?0:1;
        auto c=active_==0?a:b;seq_=c.seq;value_=c.value;limits_=limits;ready_=true;return JournalResult::Ok;
    }
    // Expected sequence is checked even when the value has not changed.
    // Successful readback is required before publishing a new durable value.
    template<class Io> JournalResult commit(Io& io,uint32_t expected,StopTargetValues next,const MaintenanceStoragePermit& permit){
        if(!permit.allowed())return JournalResult::Busy;
        if(!ready_||uncertain_)return JournalResult::Unavailable;
        if(expected!=seq_)return JournalResult::Conflict;
        if(!valid(next,limits_))return JournalResult::Corrupt;
        if(active_>=0&&next==value_){
            auto bytes=encode(seq_,value_);auto m=io.matches(active_,bytes.data(),bytes.size());
            if(m!=SlotMatch::Equal)uncertain_=true;
            return m==SlotMatch::Equal?JournalResult::Unchanged:m==SlotMatch::IoError?JournalResult::IoError:JournalResult::Conflict;
        }
        if(seq_==UINT32_MAX)return JournalResult::Conflict;
        auto bytes=encode(seq_+1,next);int dest=active_==0?1:0;
        if(!io.write(dest,bytes.data(),bytes.size())){uncertain_=true;return JournalResult::IoError;}
        auto m=io.matches(dest,bytes.data(),bytes.size());
        if(m!=SlotMatch::Equal){uncertain_=true;return m==SlotMatch::IoError?JournalResult::IoError:JournalResult::VerifyFailed;}
        active_=dest;++seq_;value_=next;return JournalResult::Ok;
    }
private:
    static constexpr uint32_t Magic=0x31545347; // GST1
    struct Candidate {SlotRead status=SlotRead::Invalid;bool valid=false;uint32_t seq=0;StopTargetValues value{};};
    static void put(uint8_t* p,uint32_t v){for(unsigned i=0;i<4;++i)p[i]=uint8_t(v>>(8*i));}
    static uint32_t get(const uint8_t* p){uint32_t v=0;for(unsigned i=0;i<4;++i)v|=uint32_t(p[i])<<(8*i);return v;}
    static std::array<uint8_t,ImageSize> encode(uint32_t seq,StopTargetValues v){
        std::array<uint8_t,ImageSize> b{};put(b.data(),Magic);put(b.data()+4,seq);put(b.data()+8,v.weightG);put(b.data()+12,v.volumeMl);put(b.data()+16,v.seconds);put(b.data()+20,ProfileLibrary::checksum(b.data(),20));return b;
    }
    template<class Io> static Candidate inspect(Io& io,int slot,StopPreferenceLimits l){
        Candidate c;std::array<uint8_t,ImageSize> b{};size_t n=0;c.status=io.read(slot,b.data(),b.size(),n);
        if(c.status!=SlotRead::Ok||n!=b.size()||get(b.data())!=Magic||get(b.data()+20)!=ProfileLibrary::checksum(b.data(),20))return c;
        c.seq=get(b.data()+4);c.value={get(b.data()+8),get(b.data()+12),get(b.data()+16)};c.valid=c.seq&&valid(c.value,l);return c;
    }
    StopPreferenceLimits limits_{};StopTargetValues value_{};uint32_t seq_=0;int active_=-1;bool ready_=false,uncertain_=false;
};
}
