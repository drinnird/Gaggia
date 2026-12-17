#pragma once
#include "TimingInline.h"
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
GAGGIA_TIMING_INLINE bool timingFor(unsigned rate, LineTiming& t) {
    // No rate table or jump table in the interrupt path. Values remain
    // identical to the legacy model, including rounded 60/120 Hz periods.
    if(rate==50) {t={50,1,20000,6000};return true;}
    if(rate==60) {t={60,1,16667,5000};return true;}
    if(rate==100){t={100,2,10000,6000};return true;}
    if(rate==120){t={120,2,8333,5000};return true;}
    return false;
}
// Conservative test policy only: classify a window of 32 intervals, each
// within +/- 5% of one nominal period. No auto fallback to saved settings.
class FrequencyQualifier {
public:
    GAGGIA_TIMING_INLINE void reset() { haveEdge_=false; count_=0; candidates_=15; last_=0; }
    GAGGIA_TIMING_INLINE unsigned edge(uint64_t now) {
        if(!haveEdge_) { haveEdge_=true; last_=now; return 0; }
        if(now<=last_) { reset(); return 0; }
        const auto delta=now-last_;
        last_=now;
        // Exactly the old integer bounds: nominal * 95/100 and *105/100.
        if(delta<19000 || delta>21000) candidates_ &= ~1u;
        if(delta<15833 || delta>17500) candidates_ &= ~2u;
        if(delta<9500 || delta>10500) candidates_ &= ~4u;
        if(delta<7916 || delta>8749) candidates_ &= ~8u;
        if(!candidates_) { reset(); haveEdge_=true; last_=now; return 0; }
        if(count_<32) ++count_;
        if(count_!=32) return 0;
        if(candidates_==1) return 50;
        if(candidates_==2) return 60;
        if(candidates_==4) return 100;
        if(candidates_==8) return 120;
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
    GAGGIA_TIMING_INLINE bool configure(unsigned qualifiedRate, uint64_t lastQualifiedEdge) {
        // Keep generation monotonically changing across reset/configure.
        cancelGate(); armed_=false; qualified_=false; fault_=Fault::None;
        lastNow_=lastEdge_=lastQualifiedEdge; leaseEnd_=0; intervalCount_=totalCount_=0;
        if(!timingFor(qualifiedRate,timing_)) { trip(Fault::BadRate); return false; }
        core_.configure(timing_.divider); qualified_=true; return true;
    }
    GAGGIA_TIMING_INLINE bool authorize(uint64_t now,uint64_t leaseUs) {
        advance(now);
        if(!qualified_ || fault_!=Fault::None || leaseUs==0 || leaseUs>30000 || now>UINT64_MAX-leaseUs) return false;
        // Provisional test lease; real limits require safety/timing review.
        armed_=true; leaseEnd_=now+leaseUs; return true;
    }
    GAGGIA_TIMING_INLINE bool command(uint64_t now,unsigned demand) {
        advance(now);
        if(demand==0) { off(); return true; }
        if(!armed_ || fault_!=Fault::None || demand>100) { off(); return false; }
        core_.setDemand(demand); return true;
    }
    GAGGIA_TIMING_INLINE void stop(uint64_t now) { advance(now); off(); }
    GAGGIA_TIMING_INLINE void advance(uint64_t now) {
        if(now<lastNow_) { trip(Fault::ClockRegression); return; }
        lastNow_=now;
        if(gate_ && now>=gateEnd_) cancelGate();
        // Missing even a single expected edge invalidates divider alignment.
        if(qualified_ && now-lastEdge_>static_cast<uint32_t>(timing_.nominalUs)*120u/100u) trip(Fault::LineLost);
        if(armed_ && now>=leaseEnd_) trip(Fault::LeaseExpired);
    }
    GAGGIA_TIMING_INLINE EdgeResult edge(uint64_t now,bool timerCanArm=true) {
        advance(now);
        if(!qualified_ || fault_!=Fault::None) return {};
        auto delta=now-lastEdge_;
        // Rejected early noise must not postpone the valid edge deadline.
        if(delta<static_cast<uint32_t>(timing_.nominalUs)*80u/100u) return {};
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
    GAGGIA_TIMING_INLINE void timerExpired(uint64_t now,uint64_t generation) {
        advance(now);
        if(gate_ && generation==generation_ && now>=gateEnd_) cancelGate();
    }
    GAGGIA_TIMING_INLINE uint64_t takeCount() { auto count=intervalCount_; intervalCount_=0; return count; }
    GAGGIA_TIMING_INLINE uint64_t totalCount() const { return totalCount_; }
    GAGGIA_TIMING_INLINE bool gate() const { return gate_; }
    GAGGIA_TIMING_INLINE bool armed() const { return armed_; }
    GAGGIA_TIMING_INLINE Fault fault() const { return fault_; }
private:
    GAGGIA_TIMING_INLINE void cancelGate() { gate_=false; gateEnd_=0; ++generation_; }
    GAGGIA_TIMING_INLINE void off() { core_.setDemand(0); armed_=false; leaseEnd_=0; cancelGate(); }
    GAGGIA_TIMING_INLINE void trip(Fault f) { if(fault_==Fault::None) fault_=f; qualified_=false; off(); }
    PsmCore core_;
    LineTiming timing_{};
    Fault fault_=Fault::None;
    bool qualified_=false, armed_=false, gate_=false;
    uint64_t lastNow_=0,lastEdge_=0,leaseEnd_=0,gateEnd_=0,generation_=0;
    uint64_t intervalCount_=0,totalCount_=0;
};
}
