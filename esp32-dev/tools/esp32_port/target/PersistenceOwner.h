#pragma once
// Storage service only. No automatic writes, controller requests, remote
// permission, or calls from an ISR. CRC detects damage, not malicious edits.
#include "ProfileJournal.h"
#include "MachineSettingsApi.h"
#include "OperationalStatus.h"
namespace gaggia::target {
struct BootStoragePermit {
    bool localMaintenance=false,tasksNotStarted=false,outputsOff=false;
    bool allowed()const{return localMaintenance&&tasksNotStarted&&outputsOff;}
};
struct MaintenanceStoragePermit {
    bool localMaintenance=false,exclusiveIo=false,outputsOff=false;
    MachineView view{};
    bool allowed()const{return localMaintenance&&exclusiveIo&&outputsOff&&view.mode==MachineMode::Storage&&!view.grant.allowed;}
};
// The revision published by the controller is boot-local. A separate monotonic
// disk sequence orders A/B records across reboot. Never restore a web revision.
class BrewSettingsJournal {
public:
    static constexpr size_t ImageSize=16;
    static bool valid(uint16_t deci,const MachineSettings& config){return deci>=850&&deci<=980&&defaultBrewTemperatureAllowed(float(deci)/10,config);}
    bool ready()const{return ready_;}
    bool uncertain()const{return uncertain_;}
    uint32_t sequence()const{return sequence_;}
    uint16_t durableDeciC()const{return deci_;}
    int activeSlot()const{return active_;}
    template<class Io> JournalResult boot(Io& io,MachineSettings& config,const BootStoragePermit& permit){
        if(!permit.allowed()||ready_)return JournalResult::Busy;
        const auto a=inspect(io,0,config),b=inspect(io,1,config);
        if(a.status==SlotRead::IoError||b.status==SlotRead::IoError)return JournalResult::IoError;
        if(!a.valid&&!b.valid){
            if(a.status!=SlotRead::Missing||b.status!=SlotRead::Missing)return JournalResult::Corrupt;
            ready_=true;return JournalResult::Empty;
        }
        if(a.valid&&b.valid&&a.sequence==b.sequence&&a.deci!=b.deci)return JournalResult::Conflict;
        const int pick=a.valid&&(!b.valid||a.sequence>=b.sequence)?0:1;
        const auto selected=pick==0?a:b;
        // The supplied config belongs to the local boot owner, before tasks.
        // Only the default brew target is restored, never calibration or limits.
        config.thermal.brewTemp=float(selected.deci)/10;
        active_=pick;sequence_=selected.sequence;deci_=selected.deci;ready_=true;return JournalResult::Ok;
    }
    template<class Io> JournalResult commit(Io& io,BrewSettingsSnapshot s,const MachineSettings& config,const MaintenanceStoragePermit& permit){
        if(!permit.allowed())return JournalResult::Busy;
        if(!ready_||uncertain_)return JournalResult::Unavailable;
        if(!s.revision||s.revision>0xfffff||!valid(s.deciC,config))return JournalResult::Corrupt;
        if(active_>=0&&s.deciC==deci_){
            const auto bytes=encode(sequence_,deci_);const auto m=io.matches(active_,bytes.data(),bytes.size());
            if(m!=SlotMatch::Equal)uncertain_=true;
            return m==SlotMatch::Equal?JournalResult::Unchanged:m==SlotMatch::IoError?JournalResult::IoError:JournalResult::Conflict;
        }
        if(sequence_==UINT32_MAX)return JournalResult::Conflict;
        const auto bytes=encode(sequence_+1,s.deciC);const int dest=active_==0?1:0;
        if(!io.write(dest,bytes.data(),bytes.size())){uncertain_=true;return JournalResult::IoError;}
        const auto m=io.matches(dest,bytes.data(),bytes.size());
        if(m!=SlotMatch::Equal){uncertain_=true;return m==SlotMatch::IoError?JournalResult::IoError:JournalResult::VerifyFailed;}
        active_=dest;++sequence_;deci_=s.deciC;return JournalResult::Ok;
    }
private:
    static constexpr uint32_t Magic=0x31534247; // GBS1, canonical little endian
    struct Candidate{SlotRead status=SlotRead::Invalid;bool valid=false;uint32_t sequence=0;uint16_t deci=0;};
    static void put32(uint8_t* p,uint32_t v){for(unsigned i=0;i<4;++i)p[i]=uint8_t(v>>(8*i));}
    static uint32_t get32(const uint8_t* p){uint32_t v=0;for(unsigned i=0;i<4;++i)v|=uint32_t(p[i])<<(8*i);return v;}
    static std::array<uint8_t,ImageSize> encode(uint32_t seq,uint16_t deci){
        std::array<uint8_t,ImageSize> b{};put32(b.data(),Magic);put32(b.data()+4,seq);put32(b.data()+8,deci);put32(b.data()+12,ProfileLibrary::checksum(b.data(),12));return b;
    }
    template<class Io> static Candidate inspect(Io& io,int slot,const MachineSettings& config){
        Candidate c;std::array<uint8_t,ImageSize> b{};size_t n=0;c.status=io.read(slot,b.data(),b.size(),n);
        if(c.status!=SlotRead::Ok||n!=b.size()||get32(b.data())!=Magic||get32(b.data()+12)!=ProfileLibrary::checksum(b.data(),12))return c;
        c.sequence=get32(b.data()+4);const auto value=get32(b.data()+8);if(!c.sequence||value>UINT16_MAX||!valid(uint16_t(value),config))return c;
        c.deci=uint16_t(value);c.valid=true;return c;
    }
    bool ready_=false,uncertain_=false;int active_=-1;uint32_t sequence_=0;uint16_t deci_=0;
};
struct PersistenceResult {JournalResult profiles=JournalResult::Unavailable,settings=JournalResult::Unavailable;};
// Independent commits: successful profile durability does not imply successful
// settings durability. A power cut between files may preserve different epochs.
// The local owner must hold the maintenance exclusion until BOTH return.
class PersistenceOwner {
public:
    PersistenceOwner(ProfileJournal& profiles,BrewSettingsJournal& settings):profiles_(profiles),settings_(settings){}
    template<class ProfileIo,class SettingsIo> PersistenceResult boot(ProfileIo& pi,SettingsIo& si,ProfileLibrary& bank,MachineSettings& config,const BootStoragePermit& permit){
        if(!permit.allowed())return {JournalResult::Busy,JournalResult::Busy};
        return {profiles_.boot(pi,bank,true),settings_.boot(si,config,permit)};
    }
    template<class ProfileIo,class SettingsIo> PersistenceResult commit(ProfileIo& pi,SettingsIo& si,const ProfileLibrary& bank,BrewSettingsSnapshot s,const MachineSettings& config,const MaintenanceStoragePermit& permit){
        if(!permit.allowed())return {JournalResult::Busy,JournalResult::Busy};
        return {profiles_.commit(pi,bank,permit.view,true),settings_.commit(si,s,config,permit)};
    }
    // Same service owner as the catalog; settings snapshot is atomic. No I/O.
    // Matches is equality to the last verified record, not a live disk scan.
    StorageStatus status(const ProfileLibrary& bank,BrewSettingsSnapshot s)const{
        using D=DurabilityState;
        const auto profile=profiles_.uncertain()?D::Uncertain:!profiles_.ready()?D::Unavailable:profiles_.activeSlot()<0?D::NoRecord:bank.generation()==profiles_.durableGeneration()?D::Matches:D::Changed;
        const auto setting=settings_.uncertain()?D::Uncertain:!settings_.ready()||!s.revision?D::Unavailable:settings_.activeSlot()<0?D::NoRecord:s.deciC==settings_.durableDeciC()?D::Matches:D::Changed;
        return {profile,setting};
    }
private:
    ProfileJournal& profiles_;BrewSettingsJournal& settings_;
};
}
