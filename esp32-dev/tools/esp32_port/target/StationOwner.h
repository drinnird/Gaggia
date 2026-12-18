#pragma once
// Single network-task owner. No machine or actuator access. Radio callbacks
// only publish link identity; all socket/session teardown happens in this owner.
#include <cstdint>
namespace gaggia::target {
struct StationLink {uint32_t ipv4=0,epoch=0; bool ready()const{return ipv4!=0;}};
struct StationPolicy {uint64_t connectUs=0,retryInitialUs=0,retryMaxUs=0,serviceRetryUs=0;};
enum class StationState:uint8_t {Disabled,Connecting,Backoff,Online,Fault};
struct StationStats {uint32_t attempts=0,connectTimeouts=0,linkChanges=0,serviceFailures=0;};
template<class Radio,class Service> class StationOwner {
public:
    StationOwner(Radio& radio,Service& service,StationPolicy policy):radio_(radio),service_(service),policy_(policy){}
    StationOwner(const StationOwner&)=delete;StationOwner& operator=(const StationOwner&)=delete;
    StationState state()const{return state_;} StationStats stats()const{return stats_;} bool serving()const{return serving_;}
    // Radio is prepared explicitly by trusted local code, with no connection yet.
    bool start(uint64_t now){
        if(state_!=StationState::Disabled||!valid()||!radio_.prepared()||(seen_&&now<last_))return false;
        seen_=true;last_=now;retry_=policy_.retryInitialUs;attempt(now);return true;
    }
    bool step(uint64_t now,bool allowNetwork,bool allowService){
        if(state_==StationState::Disabled||state_==StationState::Fault)return false;
        if(now<last_){halt(StationState::Fault);return false;}
        last_=now;
        if(!allowNetwork){halt(StationState::Disabled);return false;}
        const auto link=radio_.link();
        if(state_==StationState::Online&&(!link.ready()||link.epoch!=active_.epoch||link.ipv4!=active_.ipv4)){
            // Even a same-address reconnect destroys the previous transport identity.
            count(stats_.linkChanges);stopService();active_={};
            if(link.ready()){online(now,link);return true;}
            radio_.cancelAttempt();backoff(now);return true;
        }
        switch(state_){
        case StationState::Connecting:
            if(link.ready()){online(now,link);return true;}
            if(now-since_>=policy_.connectUs){count(stats_.connectTimeouts);radio_.cancelAttempt();backoff(now);}return true;
        case StationState::Backoff:
            if(now-since_>=wait_)attempt(now);
            return true;
        case StationState::Online:
            if(!allowService){if(serving_)stopService();serviceWait_=false;return true;}
            if(serving_){if(!service_.step(now)){stopService();serviceFailed(now);}return true;}
            if(!serviceWait_||now-serviceSince_>=policy_.serviceRetryUs){
                if(service_.start(now)){serving_=true;serviceWait_=false;}
                else{stopService();serviceFailed(now);}
            }return true;
        default:return false;
        }
    }
    void stop(){halt(StationState::Disabled);}
private:
    static void count(uint32_t& n){if(n!=UINT32_MAX)++n;}
    bool valid()const{return policy_.connectUs&&policy_.retryInitialUs&&policy_.retryMaxUs>=policy_.retryInitialUs&&policy_.serviceRetryUs;}
    void stopService(){service_.stop();serving_=false;}
    void serviceFailed(uint64_t now){count(stats_.serviceFailures);serviceSince_=now;serviceWait_=true;}
    void attempt(uint64_t now){count(stats_.attempts);since_=now;if(radio_.beginAttempt())state_=StationState::Connecting;else{radio_.cancelAttempt();backoff(now);}}
    void backoff(uint64_t now){state_=StationState::Backoff;since_=now;wait_=retry_;retry_=retry_>policy_.retryMaxUs/2?policy_.retryMaxUs:retry_*2;}
    void online(uint64_t now,StationLink link){state_=StationState::Online;active_=link;since_=now;retry_=policy_.retryInitialUs;serviceWait_=false;}
    void halt(StationState state){stopService();radio_.shutdown();active_={};serviceWait_=false;state_=state;}
    Radio& radio_;Service& service_;const StationPolicy policy_;StationStats stats_{};StationState state_=StationState::Disabled;StationLink active_{};
    uint64_t last_=0,since_=0,retry_=0,wait_=0,serviceSince_=0;bool seen_=false,serving_=false,serviceWait_=false;
};
}
