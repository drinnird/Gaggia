#pragma once
// Local-only commissioning coordinator. No HTTP route, machine command, or
// storage access. One lower-priority service owner calls every method. The
// caller independently authenticates local enrollment and grants networking.
#include "StationOwner.h"
#include "WebPassword.h"
#include "OperationalStatus.h"
#include <cstring>
namespace gaggia::target {
struct EnrollmentPolicy {uint64_t linkTimeoutUs=0,kdfTimeoutUs=0;};
struct EnrollmentInput {
    std::string_view ssid{},wifiPassword{},ownerPassword{};
    const uint8_t* cert=nullptr;size_t certLen=0;
    const uint8_t* key=nullptr;size_t keyLen=0;
};
// Native HTTP requires only station credentials; no owner password or DER.
inline bool validStationCredentials(std::string_view ssid,std::string_view wifiPassword){
    return !ssid.empty()&&ssid.size()<=32&&ssid.find('\0')==std::string_view::npos&&
        wifiPassword.size()>=8&&wifiPassword.size()<=63&&wifiPassword.find('\0')==std::string_view::npos;
}
// One validation contract for staging and the service-owner enrollment.
inline bool validEnrollmentNetwork(std::string_view ssid,std::string_view wifiPassword,const uint8_t* cert,size_t certLen,const uint8_t* key,size_t keyLen){
    return validStationCredentials(ssid,wifiPassword)&&cert&&certLen&&certLen<=4096&&key&&keyLen&&keyLen<=1024;
}
inline bool validEnrollmentInput(const EnrollmentInput& in){
    return validEnrollmentNetwork(in.ssid,in.wifiPassword,in.cert,in.certLen,in.key,in.keyLen)&&
        in.ownerPassword.size()>=15&&in.ownerPassword.size()<=128&&in.ownerPassword.find('\0')==std::string_view::npos;
}
// Boot-to-service handoff only. The trusted caller serializes staging before
// launch; only the service owner may read/clear after successful task release.
// No disk or remote provisioning. Never retain the returned view after clear.
class PendingEnrollment {
public:
    PendingEnrollment()=default;
    PendingEnrollment(const PendingEnrollment&)=delete;
    PendingEnrollment& operator=(const PendingEnrollment&)=delete;
    ~PendingEnrollment(){wipe();}
    bool ready()const{return ready_;}
    bool stage(const EnrollmentInput& in){
        if(ready_||!validEnrollmentInput(in))return false;
        ns_=in.ssid.size();nw_=in.wifiPassword.size();no_=in.ownerPassword.size();nc_=in.certLen;nk_=in.keyLen;
        std::memcpy(ssid_.data(),in.ssid.data(),ns_);std::memcpy(wifi_.data(),in.wifiPassword.data(),nw_);std::memcpy(owner_.data(),in.ownerPassword.data(),no_);std::memcpy(cert_.data(),in.cert,nc_);std::memcpy(key_.data(),in.key,nk_);ready_=true;return true;
    }
    EnrollmentInput input()const{return ready_?EnrollmentInput{{ssid_.data(),ns_},{wifi_.data(),nw_},{owner_.data(),no_},cert_.data(),nc_,key_.data(),nk_}:EnrollmentInput{};}
    void wipe(){auto clear=[](auto& a){volatile uint8_t* ptr=reinterpret_cast<volatile uint8_t*>(a.data());for(size_t i=0;i<a.size();++i)ptr[i]=0;};clear(ssid_);clear(wifi_);clear(owner_);clear(cert_);clear(key_);ns_=nw_=no_=nc_=nk_=0;ready_=false;}
private:
    std::array<char,32> ssid_{};std::array<char,63> wifi_{};std::array<char,128> owner_{};
    std::array<uint8_t,4096> cert_{};std::array<uint8_t,1024> key_{};
    size_t ns_=0,nw_=0,no_=0,nc_=0,nk_=0;bool ready_=false;
};
// Backend owns station, TLS fixture and existing owner-login authority. It
// must copy/parse caller-owned credentials synchronously and roll back only
// resources it acquired. No retained view of the caller's buffers.
template<class Backend> class LocalEnrollment {
public:
    LocalEnrollment(Backend& backend,EnrollmentPolicy policy):backend_(backend),policy_(policy){}
    LocalEnrollment(const LocalEnrollment&)=delete;LocalEnrollment& operator=(const LocalEnrollment&)=delete;
    ~LocalEnrollment(){wipe();} // explicit stop by the owner handles backend teardown
    EnrollmentState state()const{return state_;}
    EnrollmentFailure failure()const{return failure_;}
    bool start(uint64_t now,bool trustedLocal,bool allowNetwork,const EnrollmentInput& in){
        if(state_!=EnrollmentState::Off)return false;
        if(!trustedLocal||!allowNetwork){failure_=EnrollmentFailure::Permission;return false;}
        if(seen_&&now<last_){failure_=EnrollmentFailure::Clock;return false;}
        if(!validEnrollmentInput(in)||!policy_.linkTimeoutUs||!policy_.kdfTimeoutUs){failure_=EnrollmentFailure::InvalidInput;return false;}
        if(!backend_.acquire()){failure_=EnrollmentFailure::Unavailable;return false;}
        owned_=true;seen_=true;last_=since_=now;failure_=EnrollmentFailure::None;
        // Certificate/key parsing completes before association or service
        // admission. The coordinator never stores either DER blob.
        if(!backend_.configureTls(in.cert,in.certLen,in.key,in.keyLen))return fail(EnrollmentFailure::Certificate);
        if(!backend_.startRadio(now,in.ssid,in.wifiPassword))return fail(EnrollmentFailure::Radio);
        std::copy(in.ownerPassword.begin(),in.ownerPassword.end(),pending_.begin());length_=in.ownerPassword.size();
        state_=EnrollmentState::WaitingForLink;return true;
    }
    // Restore a verifier only after an independent protected-storage owner has
    // authenticated the complete record and local startup permission is granted.
    // No plaintext owner password, disk access or automatic boot admission.
    bool restore(uint64_t now,bool trustedLocal,bool allowNetwork,bool authenticated,
                 std::string_view ssid,std::string_view wifi,const uint8_t* cert,size_t certLen,
                 const uint8_t* key,size_t keyLen,const PasswordRecord& verifier){
        if(state_!=EnrollmentState::Off)return false;
        if(!trustedLocal||!allowNetwork||!authenticated){failure_=EnrollmentFailure::Permission;return false;}
        if(seen_&&now<last_){failure_=EnrollmentFailure::Clock;return false;}
        if(!validEnrollmentNetwork(ssid,wifi,cert,certLen,key,keyLen)||!verifier.valid()||!policy_.linkTimeoutUs){failure_=EnrollmentFailure::InvalidInput;return false;}
        if(!backend_.acquire()){failure_=EnrollmentFailure::Unavailable;return false;}
        owned_=true;seen_=true;last_=since_=now;failure_=EnrollmentFailure::None;
        if(!backend_.configureTls(cert,certLen,key,keyLen))return fail(EnrollmentFailure::Certificate);
        if(!backend_.installStoredVerifier(verifier))return fail(EnrollmentFailure::Install);
        if(!backend_.startRadio(now,ssid,wifi))return fail(EnrollmentFailure::Radio);
        restored_=true;state_=EnrollmentState::WaitingForLink;return true;
    }
    // Identity-only protected restore for first-time panel enrollment or
    // after Forget. No listener before association; scan radio only.
    bool restoreOffline(uint64_t now,bool trustedLocal,bool allowNetwork,bool authenticated,
                        const uint8_t* cert,size_t certLen,const uint8_t* key,size_t keyLen,const PasswordRecord& verifier){
        if(state_!=EnrollmentState::Off)return false;
        if(!trustedLocal||!allowNetwork||!authenticated){failure_=EnrollmentFailure::Permission;return false;}
        if(seen_&&now<last_){failure_=EnrollmentFailure::Clock;return false;}
        if(!cert||!certLen||certLen>4096||!key||!keyLen||keyLen>1024||!verifier.valid()){failure_=EnrollmentFailure::InvalidInput;return false;}
        if(!backend_.acquire()){failure_=EnrollmentFailure::Unavailable;return false;}
        owned_=true;seen_=true;last_=since_=now;failure_=EnrollmentFailure::None;
        if(!backend_.configureTls(cert,certLen,key,keyLen))return fail(EnrollmentFailure::Certificate);
        if(!backend_.installStoredVerifier(verifier))return fail(EnrollmentFailure::Install);
        if(!backend_.startDiscovery())return fail(EnrollmentFailure::Radio);
        restored_=true;state_=EnrollmentState::Configured;return true;
    }
    // Explicit native HTTP path. The backend must implement its existing
    // passwordless station-bound HTTP listener; never call from TLS targets.
    // Offline mode enables scan only, with no listener until local Wi-Fi join.
    bool restoreHttp(uint64_t now,bool trustedLocal,bool allowNetwork,bool offline,
                     std::string_view ssid={},std::string_view wifi={}){
        if(state_!=EnrollmentState::Off)return false;
        if(!trustedLocal||!allowNetwork){failure_=EnrollmentFailure::Permission;return false;}
        if(seen_&&now<last_){failure_=EnrollmentFailure::Clock;return false;}
        if((offline?(!ssid.empty()||!wifi.empty()):!validStationCredentials(ssid,wifi))||!policy_.linkTimeoutUs){failure_=EnrollmentFailure::InvalidInput;return false;}
        if(!backend_.acquire()){failure_=EnrollmentFailure::Unavailable;return false;}
        owned_=true;seen_=true;last_=since_=now;failure_=EnrollmentFailure::None;
        if(!backend_.configureTls(nullptr,0,nullptr,0))return fail(EnrollmentFailure::Certificate);
        if(!(offline?backend_.startDiscovery():backend_.startRadio(now,ssid,wifi)))return fail(EnrollmentFailure::Radio);
        restored_=true;state_=offline?EnrollmentState::Configured:EnrollmentState::WaitingForLink;return true;
    }
    bool step(uint64_t now,bool trustedLocal,bool allowNetwork,bool allowService){
        if(state_==EnrollmentState::Off||state_==EnrollmentState::Failed)return false;
        if(now<last_)return fail(EnrollmentFailure::Clock);
        last_=now;
        if(!allowNetwork||(state_!=EnrollmentState::Configured&&!trustedLocal))return fail(EnrollmentFailure::Permission);
        if(state_==EnrollmentState::WaitingForLink&&now-since_>=policy_.linkTimeoutUs){
            if(restored_&&backend_.recoverDiscovery()){state_=EnrollmentState::Configured;failure_=EnrollmentFailure::LinkTimeout;return true;}
            return fail(EnrollmentFailure::LinkTimeout);
        }
        if(state_==EnrollmentState::Deriving&&now-since_>=policy_.kdfTimeoutUs)return fail(EnrollmentFailure::KdfTimeout);
        // The radio may associate to obtain qualified entropy, but the
        // listener is never permitted while enrollment is incomplete.
        if(!backend_.networkStep(now,state_==EnrollmentState::Configured&&allowService))return fail(EnrollmentFailure::Radio);
        if(state_==EnrollmentState::Configured)return true;
        const auto link=backend_.link();
        if(state_==EnrollmentState::WaitingForLink){
            if(!link.ready())return true;
            if(restored_){state_=EnrollmentState::Configured;return true;}
            const bool ok=backend_.beginKdf(std::string_view(pending_.data(),length_));wipe();
            if(!ok)return fail(EnrollmentFailure::EntropyOrKdf);
            if(!same(link,backend_.link()))return fail(EnrollmentFailure::LinkChanged);
            link_=link;since_=now;state_=EnrollmentState::Deriving;return true;
        }
        if(!same(link_,link))return fail(EnrollmentFailure::LinkChanged);
        // The backend uses the already-qualified maximum of 128 HMACs per
        // slice. This is an operation bound, not a target elapsed-time bound.
        const auto work=backend_.stepKdf();
        if(!same(link_,backend_.link()))return fail(EnrollmentFailure::LinkChanged);
        if(work==PasswordWork::Pending)return true;
        if(work!=PasswordWork::Done)return fail(EnrollmentFailure::EntropyOrKdf);
        if(!backend_.installKdf())return fail(EnrollmentFailure::Install);
        if(!same(link_,backend_.link()))return fail(EnrollmentFailure::LinkChanged);
        state_=EnrollmentState::Configured;return true;
    }
    // Explicit local cancel/disable. An error requires a fresh enrollment,
    // not a silent retry with cached secrets. Monotonic history is retained.
    void stop(){cleanup();state_=EnrollmentState::Off;failure_=EnrollmentFailure::None;}
private:
    static bool same(StationLink a,StationLink b){return a.ready()&&b.ready()&&a.ipv4==b.ipv4&&a.epoch==b.epoch;}
    void wipe(){volatile char* p=pending_.data();for(size_t i=0;i<pending_.size();++i)p[i]=0;length_=0;}
    void cleanup(){wipe();restored_=false;link_={};if(owned_){backend_.release();owned_=false;}}
    bool fail(EnrollmentFailure why){cleanup();state_=EnrollmentState::Failed;failure_=why;return false;}
    Backend& backend_;const EnrollmentPolicy policy_;std::array<char,128> pending_{};size_t length_=0;
    EnrollmentState state_=EnrollmentState::Off;EnrollmentFailure failure_=EnrollmentFailure::None;StationLink link_{};
    uint64_t last_=0,since_=0;bool owned_=false,seen_=false,restored_=false;
};
}
