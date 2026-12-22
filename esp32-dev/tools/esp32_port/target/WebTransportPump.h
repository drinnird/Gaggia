#pragma once
// Cooperative transport adapter. Only a trusted transport owner may start a
// connection after completing TLS authentication/provisioning. Each tick does
// at most one read, one write OR one KDF slice by default. The isolated USB
// owner may explicitly allow two consecutive successful writes; stop on
// backpressure or a partial write. No extra reads or KDF slices.
// Io must be nonblocking; Wait implies retry the same pointer/size next tick.
// A Closed result tells the caller to release its TLS/socket context. Never
// drive a second connection concurrently with this service workspace.
#include "WebConnection.h"
namespace gaggia::target {
enum class TransportIoState:uint8_t {Progress,Wait,End,Error};
struct TransportIo {TransportIoState state=TransportIoState::Error;size_t count=0;};
template<class Connection,class Io,unsigned MaxWrites=1> class WebTransportPump {
    static_assert(MaxWrites>=1&&MaxWrites<=2,"Bounded transport write quantum");
public:
    WebTransportPump(Connection& connection,Io& io):connection_(connection),io_(io){}
    WebTransportPump(const WebTransportPump&)=delete;WebTransportPump& operator=(const WebTransportPump&)=delete;
    ~WebTransportPump(){abort();}
    bool begin(bool establishedTls,uint64_t now){if(active_||!connection_.begin(establishedTls,now))return false;active_=true;completed_=false;return true;}
    bool completed()const{return completed_;}
    bool step(uint64_t now){
        if(!active_)return false;
        const auto before=connection_.state();connection_.poll(now);
        const auto state=connection_.state();
        if(state==ConnectionState::Closed||(waitingRead_&&state!=ConnectionState::Receiving)){abort();return false;}
        // Even a completed authentication gets its own tick; a socket write
        // begins on the next service opportunity.
        if(before==ConnectionState::Authenticating)return true;
        if(state==ConnectionState::Receiving){
            const auto r=io_.read(read_.data(),read_.size());
            if(r.state==TransportIoState::Wait&&r.count==0){waitingRead_=true;return true;}
            waitingRead_=false;
            if(r.state!=TransportIoState::Progress||!r.count||r.count>read_.size()){abort();return false;}
            connection_.receive({read_.data(),r.count},now);eraseWebMemory(read_.data(),r.count);
        }else if(state==ConnectionState::Sending){
            for(unsigned i=0;i<MaxWrites;++i){
                const auto s=connection_.outgoing(now);if(s.empty()){abort();return false;}
                const auto r=io_.write(s.data(),s.size());
                if(r.state==TransportIoState::Wait&&r.count==0)return true;
                if(r.state!=TransportIoState::Progress||!r.count||r.count>s.size()){abort();return false;}
                if(!connection_.acknowledge(r.count,now)){abort();return false;}
                if(connection_.state()==ConnectionState::Closed){completed_=true;break;}
                if(r.count<s.size())break;
            }
        }
        if(connection_.state()==ConnectionState::Closed){abort();return false;}
        return true;
    }
    // External link-loss events, socket errors and cancellation must call this.
    // TLS close/free is the caller's responsibility, not a controller action.
    void abort(){if(active_)connection_.disconnect();eraseWebMemory(read_.data(),read_.size());active_=false;waitingRead_=false;}
private:
    Connection& connection_;Io& io_;std::array<char,Connection::Chunk> read_{};bool active_=false,waitingRead_=false,completed_=false;
};
}
