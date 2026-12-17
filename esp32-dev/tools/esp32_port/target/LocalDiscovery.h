#pragma once
#include <cstdint>
namespace gaggia::target {
// Discovery advertises only an established listener. It is a convenience,
// not a trust mechanism: clients still independently verify the TLS certificate.
template<class Service,class Discovery> class LocalDiscoveryService {
public:
    LocalDiscoveryService(Service& service,Discovery& discovery):service_(service),discovery_(discovery){}
    LocalDiscoveryService(const LocalDiscoveryService&)=delete;LocalDiscoveryService& operator=(const LocalDiscoveryService&)=delete;
    bool start(uint64_t now){
        if(active_||!service_.start(now))return false;
        active_=true;advertised_=discovery_.start();
        if(!advertised_){discovery_.stop();if(discoveryFailures_!=UINT32_MAX)++discoveryFailures_;}
        return true;
    }
    bool step(uint64_t now){return active_&&service_.step(now);}
    void stop(){service_.stop();if(advertised_)discovery_.stop();advertised_=active_=false;}
    bool advertised()const{return advertised_;}
    uint32_t discoveryFailures()const{return discoveryFailures_;}
private:
    Service& service_;Discovery& discovery_;bool active_=false,advertised_=false;uint32_t discoveryFailures_=0;
};
}
