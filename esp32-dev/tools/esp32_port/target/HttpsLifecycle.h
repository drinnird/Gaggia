#pragma once
// One owner, one accepted connection. Socket and crypto adapter must be nonblocking
// for I/O. A handshake step can still perform expensive public-key operations.
// No machine-control references. Link loss shuts down network services only.
#include "WebTransportPump.h"
namespace gaggia::target {
enum class AcceptState:uint8_t {Wait,Accepted,Error};
enum class HandshakeState:uint8_t {Wait,Progress,Established,Error};
enum class HttpsState:uint8_t {Stopped,Listening,Handshake,Serving,Closing};
struct HttpsPolicy {uint64_t handshakeUs=0,closeUs=0,retryUs=0;};
struct HttpsStats {uint32_t accepted=0,established=0,completed=0,failed=0,timeouts=0;};
template<class Pump,class Endpoint,bool DualSynthetic=false> class HttpsLifecycle {
public:
    HttpsLifecycle(Pump& pump,Endpoint& endpoint,HttpsPolicy policy):pump_(pump),endpoint_(endpoint),policy_(policy){}
    HttpsLifecycle(const HttpsLifecycle&)=delete;HttpsLifecycle& operator=(const HttpsLifecycle&)=delete;
    ~HttpsLifecycle(){stop();}
    HttpsState state()const{return state_;} HttpsStats stats()const{return stats_;}
    // Endpoint configuration and credential provisioning are local owner obligations.
    bool start(uint64_t now,bool linkReady){
        if(state_!=HttpsState::Stopped||!linkReady||!policy_.handshakeUs||!policy_.closeUs||!policy_.retryUs||(seen_&&now<last_))return false;
        seen_=true;last_=since_=now;cooldown_=false;
        if(!endpoint_.listen()){endpoint_.shutdown();return false;}
        state_=HttpsState::Listening;return true;
    }
    bool step(uint64_t now,bool linkReady){
        if(state_==HttpsState::Stopped)return false;
        if(!linkReady||now<last_){stop();return false;} last_=now;
        switch(state_){
        case HttpsState::Listening:{
            if(cooldown_&&now-since_<policy_.retryUs)return true;
            const auto a=endpoint_.accept();
            if(a==AcceptState::Error){increment(stats_.failed);stop();return false;}
            if(a==AcceptState::Accepted){increment(stats_.accepted);state_=HttpsState::Handshake;since_=now;}
            break;}
        case HttpsState::Handshake:{
            if(now-since_>=policy_.handshakeUs){increment(stats_.timeouts);finish(now,false);break;}
            const auto h=endpoint_.handshake();
            if(h==HandshakeState::Error){finish(now,false);break;}
            if(h==HandshakeState::Established){
                bool tls=true;if constexpr(DualSynthetic)tls=endpoint_.verifiedTls();
                if(!pump_.begin(tls,now)){finish(now,false);break;}
                increment(stats_.established);state_=HttpsState::Serving;since_=now;
            }break;}
        case HttpsState::Serving:
            if(!pump_.step(now)){
                if(pump_.completed()){state_=HttpsState::Closing;since_=now;}
                else finish(now,false);
            }break;
        case HttpsState::Closing:{
            if(now-since_>=policy_.closeUs){increment(stats_.timeouts);finish(now,false);break;}
            const auto r=endpoint_.closeNotify();
            if(r==HandshakeState::Established)finish(now,true);
            else if(r==HandshakeState::Error)finish(now,false);
            break;}
        case HttpsState::Stopped:return false;
        }
        return true;
    }
    void stop(){if(state_!=HttpsState::Stopped){pump_.abort();endpoint_.shutdown();state_=HttpsState::Stopped;}}
private:
    static void increment(uint32_t& x){if(x!=UINT32_MAX)++x;}
    void finish(uint64_t now,bool clean){pump_.abort();endpoint_.drop();increment(clean?stats_.completed:stats_.failed);state_=HttpsState::Listening;since_=now;cooldown_=!clean||!DualSynthetic;}
    Pump& pump_;Endpoint& endpoint_;const HttpsPolicy policy_;HttpsStats stats_{};HttpsState state_=HttpsState::Stopped;uint64_t since_=0,last_=0;bool seen_=false,cooldown_=false;
};
}
