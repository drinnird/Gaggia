#pragma once
#include "ShadowPump.h"
namespace gaggia::target {
// The task captures a coherent snapshot under the ISR owner lock, computes
// outside the lock, then commits under the same lock with actual time. Only
// one task may own the session and transaction. No physical actuator access.
class ShadowTransaction {
public:
    ShadowTransaction(uint64_t captured,ShadowStats observed):captured_(captured),observed_(observed){}
    ShadowTransaction(const ShadowTransaction&)=delete;
    ShadowTransaction& operator=(const ShadowTransaction&)=delete;
    void poll(uint64_t now){if(now!=captured_)invalid_=true;}
    ShadowStats stats()const{return observed_;}
    bool command(uint64_t now,unsigned demand,uint64_t lease){
        if(consumed_||now!=captured_||demand>100||(demand&&(!lease||lease>30000||now>UINT64_MAX-lease))){invalid_=true;return false;}
        planned_=true;demand_=demand;expires_=demand?now+lease:now;
        return !invalid_&&observed_.fault==ShadowFault::None&&(!demand||observed_.rate!=0);
    }
    // Caller holds the owner lock. This method does not run control/filter
    // mathematics. The original grant expiry is retained (never extended).
    template<class Pump> bool commit(uint64_t now,uint64_t maxPlanningUs,Pump& pump){
        pump.poll(now);const auto current=pump.stats();
        const bool fresh=!consumed_&&!invalid_&&planned_&&maxPlanningUs&&now>=captured_&&now-captured_<=maxPlanningUs;
        consumed_=true;
        if(!fresh||observed_.fault!=ShadowFault::None||current.fault!=ShadowFault::None||current.activations<observed_.activations){pump.command(now,0,0);return false;}
        if(!demand_)return pump.command(now,0,0);
        if(!current.rate||current.rate!=observed_.rate||now>=expires_){pump.command(now,0,0);return false;}
        if(!pump.command(now,demand_,expires_-now)){pump.command(now,0,0);return false;}
        return true;
    }
private:
    uint64_t captured_,expires_=0;ShadowStats observed_;unsigned demand_=0;bool planned_=false,invalid_=false,consumed_=false;
};
}
