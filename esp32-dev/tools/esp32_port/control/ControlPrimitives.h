#pragma once
// Portable review candidates. No GPIO, RTOS, network or flash operations.
#include <cstdint>
#include <cmath>
#include <limits>
#if defined(__FAST_MATH__) || (defined(__FINITE_MATH_ONLY__) && __FINITE_MATH_ONLY__)
#error Safety-related code requires finite-number checks; disable fast math
#endif
namespace gaggia::control {
struct Decoded { float value=0; bool valid=false; };
inline int signedBits(unsigned value,unsigned bits) {
    const auto modulus=1u<<bits; // private use: 12 or 14 bits only
    return value & (modulus/2) ? static_cast<int>(value)-static_cast<int>(modulus) : static_cast<int>(value);
}
// Nominal reference of the current PCBv3a ADS1015 decoder, not a measured calibration.
inline constexpr int Pressure1015NominalZero=166;
inline constexpr float Pressure1015NominalCountsPerBar=111.11f;
inline Decoded pressure1015(uint16_t word,bool transferOk) {
    // ADS1015 conversion register, left justified. Preserve legacy PCB formula.
    if(!transferOk || (word & 0xf)) return {};
    return {(signedBits(word>>4,12)-Pressure1015NominalZero)/Pressure1015NominalCountsPerBar,true};
}
inline Decoded temperature31855(uint32_t word,bool transferOk) {
    // Fault summary, individual faults and reserved bits must all be clear.
    if(!transferOk || (word & 0x0003000fu)) return {};
    return {signedBits(word>>18,14)*0.25f,true};
}
// An invalid publication may explicitly identify a failed transport. Unknown
// faults, register/format mismatches and timestamp errors are never retryable.
enum class SampleFailure : uint8_t { None, Transport, Integrity };
struct Sample { float value=0; uint64_t time=0; bool valid=false; SampleFailure failure=SampleFailure::None; };
inline bool usable(const Sample& s,uint64_t now,uint64_t maxAge,float low,float high) {
    return s.valid && s.failure==SampleFailure::None && s.time<=now && now-s.time<=maxAge && std::isfinite(s.value) && s.value>=low && s.value<=high;
}
// One consumer per schedule. At most one release per poll; count dropped slots.
struct Release { bool due=false; uint64_t missed=0; uint64_t late=0; bool error=false; };
class Periodic {
public:
    bool start(uint64_t now,uint64_t period) {
        active_=period!=0 && now<=UINT64_MAX-period;
        period_=period; last_=now; next_=active_?now+period:0; return active_;
    }
    Release poll(uint64_t now) {
        if(!active_ || now<last_) { active_=false; return {false,0,0,true}; }
        last_=now;
        if(now<next_) return {};
        const auto late=now-next_, missed=late/period_, remainder=late%period_;
        const auto step=period_-remainder;
        if(now>UINT64_MAX-step) {active_=false; return {false,0,0,true};}
        next_=now+step;
        return {true,missed,late,false};
    }
private: bool active_=false; uint64_t period_=0,last_=0,next_=0;
};
// All limits are supplied by a trusted fixture, not a profile. No defaults.
struct Policy {
    float minTemperature,maxTemperature,minPressure,maxPressure;
    uint64_t maxTempAge,maxPressureAge,maxControlGap,maxLease,maxSession;
    bool valid() const {
        return std::isfinite(minTemperature)&&std::isfinite(maxTemperature)&&minTemperature<maxTemperature&&
          std::isfinite(minPressure)&&std::isfinite(maxPressure)&&minPressure<maxPressure&&
          maxTempAge&&maxPressureAge&&maxControlGap&&maxLease&&maxSession&&maxLease<=maxControlGap&&maxLease<=maxSession;
    }
};
struct Inputs { Sample temperature, pressure; bool localEnable=false; bool lineQualified=false; bool stop=false; };
struct Demand { float pump=0; bool heat=false; bool valve=false; };
struct Grant { Demand demand{}; uint64_t issued=0, expires=0; bool allowed=false; };
enum class Fault { None, Policy, Clock, Deadline, Sensor, Line, Demand, Session, LocalStop };
// Serialized single-owner simulation. Deliberately no idle heating or maintenance
// authorization yet. Independent physical protection and timer expiry required.
class Supervisor {
public:
    explicit Supervisor(Policy p): policy_(p) { if(!p.valid()) fault_=Fault::Policy; }
    bool prepare(uint64_t now,const Inputs& in) {
        // Explicit reset while local control is released and sensors healthy.
        // Cannot clear a fault while a previous session remains active.
        if(active_ || in.localEnable || in.stop || !policy_.valid() || (haveTime_&&now<last_) || !healthy(now,in) || !in.lineQualified) return false;
        fault_=Fault::None; ready_=true; last_=now; haveTime_=true; return true;
    }
    Grant step(uint64_t now,const Inputs& in,Demand d) {
        if(haveTime_ && now<last_) return trip(Fault::Clock);
        if(active_ && now-last_>policy_.maxControlGap) return trip(Fault::Deadline);
        last_=now; haveTime_=true;
        if(fault_!=Fault::None) return {};
        if(in.stop) return trip(Fault::LocalStop);
        if(!healthy(now,in)) return trip(Fault::Sensor);
        if(!in.lineQualified) return trip(Fault::Line);
        if(!std::isfinite(d.pump)||d.pump<0||d.pump>100) return trip(Fault::Demand);
        if(!in.localEnable) {active_=false; ready_=false; return {};}
        if(!active_) { if(!ready_) return {}; active_=true; ready_=false; started_=now; }
        const auto elapsed=now-started_;
        if(elapsed>=policy_.maxSession) return trip(Fault::Session);
        // Bound grant by session AND sensor freshness, not simply tick duration.
        auto span=policy_.maxLease;
        auto bound=[&](uint64_t v){if(v<span)span=v;};
        bound(policy_.maxSession-elapsed);
        bound(policy_.maxTempAge-(now-in.temperature.time));
        bound(policy_.maxPressureAge-(now-in.pressure.time));
        if(!span || now>UINT64_MAX-span) return trip(Fault::Deadline);
        return {d,now,now+span,true};
    }
    Fault fault()const{return fault_;}
private:
    bool healthy(uint64_t now,const Inputs& in)const {
        return policy_.valid() && usable(in.temperature,now,policy_.maxTempAge,policy_.minTemperature,policy_.maxTemperature) && usable(in.pressure,now,policy_.maxPressureAge,policy_.minPressure,policy_.maxPressure);
    }
    Grant trip(Fault f){if(fault_==Fault::None)fault_=f; active_=ready_=false; return {};}
    const Policy policy_; Fault fault_=Fault::None;
    bool active_=false,ready_=false,haveTime_=false; uint64_t last_=0,started_=0;
};
inline Demand atTime(const Grant& g,uint64_t now) { return g.allowed&&now>=g.issued&&now<g.expires?g.demand:Demand{}; }
} // namespace
