#pragma once
// Service-owner durable preferences, never an arm or actuator command.
// Use separate trusted A/B paths and the existing maintenance storage permit.
#include "PersistenceOwner.h"
namespace gaggia::target {
// Zone IDs are stable; see DeviceTimeZone.h. Values are presentation only.
struct DisplayPrefsValues {uint32_t zone=0,hour12=1,brightness=80,sleepMinutes=5,fahrenheit=0,returnHome=0,shotTimer=1;};
inline bool operator==(DisplayPrefsValues a,DisplayPrefsValues b){return a.zone==b.zone&&a.hour12==b.hour12&&a.brightness==b.brightness&&a.sleepMinutes==b.sleepMinutes&&a.fahrenheit==b.fahrenheit&&a.returnHome==b.returnHome&&a.shotTimer==b.shotTimer;}
class DisplayPreferenceJournal {
public:
    static constexpr size_t ImageSize=36;
    static bool valid(DisplayPrefsValues v){return v.zone<9&&v.hour12<=1&&v.brightness>=10&&v.brightness<=100&&v.sleepMinutes<=60&&v.fahrenheit<=1&&v.returnHome<=1&&v.shotTimer<=1;}
    bool ready()const{return ready_;} bool uncertain()const{return uncertain_;}
    uint32_t sequence()const{return seq_;} int activeSlot()const{return active_;}
    DisplayPrefsValues value()const{return value_;}
    template<class Io> JournalResult boot(Io& io,DisplayPrefsValues defaults,const BootStoragePermit& permit){
        if(!permit.allowed()||ready_)return JournalResult::Busy;
        if(!valid(defaults))return JournalResult::Corrupt;
        auto a=inspect(io,0),b=inspect(io,1);
        if(a.status==SlotRead::IoError||b.status==SlotRead::IoError)return JournalResult::IoError;
        if(!a.valid&&!b.valid){
            if(a.status!=SlotRead::Missing||b.status!=SlotRead::Missing)return JournalResult::Corrupt;
            value_=defaults;ready_=true;return JournalResult::Empty;
        }
        if(a.valid&&b.valid&&a.seq==b.seq&&!(a.value==b.value))return JournalResult::Conflict;
        active_=a.valid&&(!b.valid||a.seq>=b.seq)?0:1;
        auto c=active_==0?a:b;seq_=c.seq;value_=c.value;ready_=true;return JournalResult::Ok;
    }
    // Expected sequence is checked even when the value has not changed.
    // Successful readback is required before publishing a new durable value.
    template<class Io> JournalResult commit(Io& io,uint32_t expected,DisplayPrefsValues next,const MaintenanceStoragePermit& permit){
        if(!permit.allowed())return JournalResult::Busy;
        if(!ready_||uncertain_)return JournalResult::Unavailable;
        if(expected!=seq_)return JournalResult::Conflict;
        if(!valid(next))return JournalResult::Corrupt;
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
    static constexpr uint32_t Magic=0x31504447; // GDP1
    struct Candidate {SlotRead status=SlotRead::Invalid;bool valid=false;uint32_t seq=0;DisplayPrefsValues value{};};
    static void put(uint8_t* p,uint32_t v){for(unsigned i=0;i<4;++i)p[i]=uint8_t(v>>(8*i));}
    static uint32_t get(const uint8_t* p){uint32_t v=0;for(unsigned i=0;i<4;++i)v|=uint32_t(p[i])<<(8*i);return v;}
    static std::array<uint8_t,ImageSize> encode(uint32_t seq,DisplayPrefsValues v){
        std::array<uint8_t,ImageSize> b{};put(b.data(),Magic);put(b.data()+4,seq);put(b.data()+8,v.zone);put(b.data()+12,v.hour12);put(b.data()+16,v.brightness);put(b.data()+20,v.sleepMinutes);put(b.data()+24,v.fahrenheit);put(b.data()+28,v.returnHome|((1u-v.shotTimer)<<1));put(b.data()+32,ProfileLibrary::checksum(b.data(),32));return b;
    }
    template<class Io> static Candidate inspect(Io& io,int slot){
        Candidate c;std::array<uint8_t,ImageSize> b{};size_t n=0;c.status=io.read(slot,b.data(),b.size(),n);
        if(c.status!=SlotRead::Ok||n!=b.size()||get(b.data())!=Magic||get(b.data()+32)!=ProfileLibrary::checksum(b.data(),32))return c;
        const auto flags=get(b.data()+28);if(flags>3)return c;
        c.seq=get(b.data()+4);c.value={get(b.data()+8),get(b.data()+12),get(b.data()+16),get(b.data()+20),get(b.data()+24),flags&1u,1u-((flags>>1)&1u)};c.valid=c.seq&&valid(c.value);return c;
    }
    DisplayPrefsValues value_{};uint32_t seq_=0;int active_=-1;bool ready_=false,uncertain_=false;
};
}
