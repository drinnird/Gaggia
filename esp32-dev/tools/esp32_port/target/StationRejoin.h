#pragma once
// Service-owner-only session network change. Does not persist credentials or
// grant network/actuator permission. The existing StationOwner owns radio/TLS.
#include "StationOwner.h"
#include "../host/lcd_preview/WifiProvisioningGate.h"
#include <array>
#include <cstring>
namespace gaggia::target {
class StationCredentials {
public:
    StationCredentials()=default;
    StationCredentials(const StationCredentials&)=delete;
    StationCredentials& operator=(const StationCredentials&)=delete;
    ~StationCredentials(){clear();}
    bool set(std::string_view ssid,std::string_view pass){
        clear();if(!lcd_preview::validWifiCredentials(ssid,pass))return false;
        std::memcpy(ssid_.data(),ssid.data(),ssid.size());std::memcpy(pass_.data(),pass.data(),pass.size());ns_=ssid.size();np_=pass.size();return true;
    }
    std::string_view ssid()const{return {ssid_.data(),ns_};}
    std::string_view pass()const{return {pass_.data(),np_};}
    void clear(){volatile char* s=ssid_.data();for(size_t i=0;i<ssid_.size();++i)s[i]=0;volatile char* p=pass_.data();for(size_t i=0;i<pass_.size();++i)p[i]=0;ns_=np_=0;}
private:
    std::array<char,32> ssid_{};std::array<char,63> pass_{};size_t ns_=0,np_=0;
};
enum class RejoinState:uint8_t {Idle,Connecting,Restoring,Connected,Restored,Failed};
template<class Radio,class Owner> class StationRejoin {
public:
    StationRejoin(Radio& radio,Owner& owner):radio_(radio),owner_(owner){}
    bool busy()const{return state_==RejoinState::Connecting||state_==RejoinState::Restoring;}
    RejoinState state()const{return state_;}
    bool begin(uint64_t now,bool admitted,std::string_view ssid,std::string_view pass){
        if(busy()||now<last_||!admitted||owner_.state()!=StationState::Online||!radio_.link().ready()||!next_.set(ssid,pass))return false;
        if(!radio_.credentials(previous_)||!radio_.matches(previous_.ssid())){next_.clear();previous_.clear();return false;}
        first_=false;state_=RejoinState::Connecting;since_=last_=now;observed_={};
        if(!restart(now,next_))rollback(now);
        return true; // accepted operation, not successful association
    }
    bool beginFirst(uint64_t now,bool admitted,std::string_view ssid,std::string_view pass){
        if(busy()||now<last_||!admitted||owner_.state()!=StationState::Disabled||!radio_.discovery()||!next_.set(ssid,pass))return false;
        previous_.clear();first_=true;state_=RejoinState::Connecting;since_=last_=now;observed_={};
        if(!restart(now,next_))rollback(now);
        return true;
    }
    // No web listener runs during either candidate or rollback verification.
    void poll(uint64_t now,bool allowed,bool idle){
        if(!busy())return;
        if(!allowed||now<last_){fail();return;}last_=now;
        if(state_==RejoinState::Connecting&&!idle){rollback(now);return;}
        if(now-since_>=Timeout){if(state_==RejoinState::Connecting)rollback(now);else fail();return;}
        if(!owner_.step(now,true,false)){if(state_==RejoinState::Connecting)rollback(now);else fail();return;}
        const auto link=radio_.link();const auto& c=state_==RejoinState::Connecting?next_:previous_;
        if(owner_.state()!=StationState::Online||!link.ready()||!radio_.matches(c.ssid())){observed_={};return;}
        const auto confirmed=radio_.link();if(confirmed.ipv4!=link.ipv4||confirmed.epoch!=link.epoch){observed_={};return;}
        if(!observed_.ready()||observed_.ipv4!=link.ipv4||observed_.epoch!=link.epoch){observed_=link;stableSince_=now;return;}
        if(now-stableSince_<Stable)return;
        state_=state_==RejoinState::Connecting?RejoinState::Connected:RejoinState::Restored;
        previous_.clear();next_.clear();observed_={};
    }
    void cancel(uint64_t now){if(state_==RejoinState::Connecting){if(now<last_)fail();else rollback(now);}}
    void reset(){if(busy())owner_.stop();previous_.clear();next_.clear();observed_={};state_=RejoinState::Idle;}
private:
    static constexpr uint64_t Timeout=30000000,Stable=250000;
    bool restart(uint64_t now,const StationCredentials& c){owner_.stop();return radio_.prepare(c.ssid(),c.pass())&&owner_.start(now);}
    void rollback(uint64_t now){next_.clear();state_=RejoinState::Restoring;since_=last_=now;observed_={};
        if(first_){owner_.stop();first_=false;if(radio_.prepareDiscovery()){state_=RejoinState::Restored;return;}fail();return;}
        if(!restart(now,previous_))fail();
    }
    void fail(){owner_.stop();previous_.clear();next_.clear();observed_={};state_=RejoinState::Failed;}
    Radio& radio_;Owner& owner_;StationCredentials previous_,next_;RejoinState state_=RejoinState::Idle;StationLink observed_{};uint64_t since_=0,last_=0,stableSince_=0;bool first_=false;
};
}
