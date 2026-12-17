#pragma once
#include <cstdint>
#include "PsmCore.h"

// Serialized event reference model, HOST ONLY. No GPIO, no ISR, no timer SDK.
// 'now' is a monotonic microsecond timestamp. Time advancement models ideal
// hardware expiry, not actual scheduling. The real driver must implement and
// verify independent expiry, atomic counting and generation-safe cancellation.
namespace gaggia::simulation {
struct LineTiming {
    unsigned edgesPerSecond;
    unsigned divider;
    uint64_t nominalUs;
    uint64_t gateUs;
};
inline bool timingFor(unsigned rate, LineTiming& t) {
    switch(rate) {
        case 50: t={50,1,20000,6000}; return true;
        case 60: t={60,1,16667,5000}; return true;
        case 100: t={100,2,10000,6000}; return true;
        case 120: t={120,2,8333,5000}; return true;
        default: return false;
    }
}
// Conservative test policy only: classify a window of 32 intervals, each
// within +/- 5% of one nominal period. No auto fallback to saved settings.
class FrequencyQualifier {
public:
    void reset() { haveEdge_=false; count_=0; candidates_=15; last_=0; }
    unsigned edge(uint64_t now) {
        if(!haveEdge_) { haveEdge_=true; last_=now; return 0; }
        if(now<=last_) { reset(); return 0; }
        const auto delta=now-last_;
        last_=now;
        constexpr unsigned rates[]={50,60,100,120};
        for(unsigned i=0;i<4;++i) {
            LineTiming t{}; timingFor(rates[i],t);
            if(delta<t.nominalUs*95/100 || delta>t.nominalUs*105/100) candidates_ &= ~(1u<<i);
        }
        if(!candidates_) { reset(); haveEdge_=true; last_=now; return 0; }
        if(count_<32) ++count_;
        if(count_!=32) return 0;
        for(unsigned i=0;i<4;++i) if(candidates_==(1u<<i)) return rates[i];
        return 0;
    }
private:
    bool haveEdge_=false;
    unsigned count_=0, candidates_=15;
    uint64_t last_=0;
};

enum class Fault { None, LineLost, LeaseExpired, TimerArmFailed, ClockRegression, BadRate };
struct EdgeResult { bool accepted=false; bool gate=false; bool counted=false; uint64_t generation=0; bool leaseSkipped=false; };
class PumpTimingModel {
public:
    // A fresh qualification is supplied by the fixture; calling this is an
    // explicit reset/rearm preparation, never an automatic response to edges.
    bool configure(unsigned qualifiedRate, uint64_t lastQualifiedEdge) {
        // Keep generation monotonically changing across reset/configure.
        cancelGate(); armed_=false; qualified_=false; fault_=Fault::None;
        lastNow_=lastEdge_=lastQualifiedEdge; leaseEnd_=0; intervalCount_=totalCount_=0;
        if(!timingFor(qualifiedRate,timing_)) { trip(Fault::BadRate); return false; }
        core_.configure(timing_.divider); qualified_=true; return true;
    }
    bool authorize(uint64_t now,uint64_t leaseUs) {
        advance(now);
        if(!qualified_ || fault_!=Fault::None || leaseUs==0 || leaseUs>30000 || now>UINT64_MAX-leaseUs) return false;
        // Provisional test lease; real limits require safety/timing review.
        armed_=true; leaseEnd_=now+leaseUs; return true;
    }
    bool command(uint64_t now,unsigned demand) {
        advance(now);
        if(demand==0) { off(); return true; }
        if(!armed_ || fault_!=Fault::None || demand>100) { off(); return false; }
        core_.setDemand(demand); return true;
    }
    void stop(uint64_t now) { advance(now); off(); }
    void advance(uint64_t now) {
        if(now<lastNow_) { trip(Fault::ClockRegression); return; }
        lastNow_=now;
        if(gate_ && now>=gateEnd_) cancelGate();
        // Missing even a single expected edge invalidates divider alignment.
        if(qualified_ && now-lastEdge_>timing_.nominalUs*120/100) trip(Fault::LineLost);
        if(armed_ && now>=leaseEnd_) trip(Fault::LeaseExpired);
    }
    EdgeResult edge(uint64_t now,bool timerCanArm=true) {
        advance(now);
        if(!qualified_ || fault_!=Fault::None) return {};
        auto delta=now-lastEdge_;
        // Rejected early noise must not postpone the valid edge deadline.
        if(delta<timing_.nominalUs*80/100) return {};
        lastEdge_=now;
        auto d=core_.acceptedEdge();
        if(!armed_) return {true,false,false,generation_};
        if(!d.enabled) { cancelGate(); return {true,false,false,generation_}; }
        // Never enable unless expiry has been successfully arranged. Reject
        // a pulse whose deadline extends past authorization expiry.
        if(!timerCanArm || now>UINT64_MAX-timing_.gateUs) { trip(Fault::TimerArmFailed); return {true,false,false,generation_}; }
        if(leaseEnd_-now<timing_.gateUs) {
            // An authorized command may be renewed before actual expiry. Do
            // not start an incompletely authorized pulse or its held half.
            // A genuine lease expiry still faults in advance().
            core_.suppressHeldDecision();cancelGate();
            return {true,false,false,generation_,true};
        }
        ++generation_; gateEnd_=now+timing_.gateUs; gate_=true;
        if(d.counted) { ++intervalCount_; ++totalCount_; }
        return {true,true,d.counted,generation_};
    }
    void timerExpired(uint64_t now,uint64_t generation) {
        advance(now);
        if(gate_ && generation==generation_ && now>=gateEnd_) cancelGate();
    }
    uint64_t takeCount() { auto count=intervalCount_; intervalCount_=0; return count; }
    uint64_t totalCount() const { return totalCount_; }
    bool gate() const { return gate_; }
    bool armed() const { return armed_; }
    Fault fault() const { return fault_; }
private:
    void cancelGate() { gate_=false; gateEnd_=0; ++generation_; }
    void off() { core_.setDemand(0); armed_=false; leaseEnd_=0; cancelGate(); }
    void trip(Fault f) { if(fault_==Fault::None) fault_=f; qualified_=false; off(); }
    PsmCore core_;
    LineTiming timing_{};
    Fault fault_=Fault::None;
    bool qualified_=false, armed_=false, gate_=false;
    uint64_t lastNow_=0,lastEdge_=0,leaseEnd_=0,gateEnd_=0,generation_=0;
    uint64_t intervalCount_=0,totalCount_=0;
};
}
