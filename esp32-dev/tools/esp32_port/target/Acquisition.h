#pragma once
#include "../control/ControlPrimitives.h"
#include <array>
// Single-owner worker candidates. No real-time task waits on these methods.
namespace gaggia::target {
using control::Sample;
// Optional local calibration evidence from the same completed transaction.
// A receipt is cleared before every attempt, and never renewed on failure.
// Normal controller acquisitions do not request receipts.
enum class RawSensorKind : uint8_t {Pressure1015, Temperature31855};
struct RawSensorReceipt {RawSensorKind kind=RawSensorKind::Pressure1015; uint32_t word=0; Sample sample{};};
inline constexpr uint8_t AdsAddress=0x48;
// AIN0 vs GND, +/-6.144 V, continuous, DR=4 (1600 SPS), comparator disabled.
inline constexpr uint16_t AdsConfig=0xc083;
// Bus methods return success only for a completed full transfer. now() is
// monotonic microseconds. A late success is deliberately invalid.
template<class Bus> class PressureWorker {
public:
    explicit PressureWorker(Bus& b):bus_(b){}
    bool configure(uint64_t maxUs,uint64_t warmupUs){
        configured_=false;
        const auto start=bus_.now();
        if(!maxUs||!warmupUs||!bus_.writeRegister(1,AdsConfig))return false;
        uint16_t cfg=0;
        if(!bus_.readRegister(1,cfg))return false;
        const auto end=bus_.now();
        if(end<start||end-start>=maxUs||end>UINT64_MAX-warmupUs||!matches(cfg))return false;
        readyAt_=end+warmupUs;last_=end;configured_=true;return true;
    }
    Sample sample(uint64_t maxUs){return sampleImpl<false>(maxUs,nullptr);}
    Sample sample(uint64_t maxUs,RawSensorReceipt* evidence){return evidence?sampleImpl<true>(maxUs,evidence):sample(maxUs);}
    bool configured()const{return configured_;}
    static bool matches(uint16_t cfg){return (cfg&0x7fff)==(AdsConfig&0x7fff);}
private:
    // Compile-time separation: normal acquisition has no receipt checks or copies.
    template<bool Capture> Sample sampleImpl(uint64_t maxUs,RawSensorReceipt* evidence){
        if constexpr(Capture)*evidence={};
        if(!configured_||!maxUs)return {};
        const auto start=bus_.now();
        if(start<last_){configured_=false;return {};}
        if(start<readyAt_)return {};
        uint16_t cfg=0, raw=0;
        if(!bus_.readRegister(1,cfg))return busFailure(start);
        if(!matches(cfg)){configured_=false;return {0,start,false,control::SampleFailure::Integrity};}
        if(!bus_.readRegister(0,raw))return busFailure(start);
        const auto end=bus_.now();
        if(end<start){configured_=false;return {0,start,false,control::SampleFailure::Integrity};}
        if(end-start>=maxUs)return busFailure(start);
        last_=end;
        auto d=control::pressure1015(raw,true);
        if(!d.valid){configured_=false;return {0,start,false,control::SampleFailure::Integrity};}
        const Sample result{d.value,start,true}; // transaction-start timestamp, not completion
        if constexpr(Capture)*evidence={RawSensorKind::Pressure1015,raw,result};
        return result;
    }
    Sample busFailure(uint64_t start){
        const auto end=bus_.now();
        if(end<start){configured_=false;return {0,start,false,control::SampleFailure::Integrity};}
        // Keep configuration candidate only; a fresh readback is mandatory
        // before any later valid reading. No new sample or timestamp renewal.
        last_=end;
        // A failed transfer is not a fresh pressure reading.
        return {0,start,false,control::SampleFailure::Transport};
    }
    Bus& bus_; bool configured_=false; uint64_t readyAt_=0,last_=0;
};
// The transport owns one read-only SPI device. Reject late results and faults.
template<bool Capture,class Bus> Sample readTemperatureImpl(Bus& bus,uint64_t maxUs,RawSensorReceipt* evidence){
    if constexpr(Capture)*evidence={};
    auto start=bus.now();uint32_t raw=0;
    if(!maxUs||!bus.readWord(raw))return {};
    auto end=bus.now();
    if(end<start||end-start>=maxUs)return {};
    auto d=control::temperature31855(raw,true);
    const Sample result{d.value,start,d.valid};
    if constexpr(Capture){if(d.valid)*evidence={RawSensorKind::Temperature31855,raw,result};}
    return result;
}
template<class Bus> Sample readTemperature(Bus& bus,uint64_t maxUs){return readTemperatureImpl<false>(bus,maxUs,nullptr);}
template<class Bus> Sample readTemperature(Bus& bus,uint64_t maxUs,RawSensorReceipt* evidence){return evidence?readTemperatureImpl<true>(bus,maxUs,evidence):readTemperature(bus,maxUs);}
// Explicit bounded RX polling for display startup. One owner and at most N bytes
// per call, no waiting for a complete frame. Not a full Nextion protocol parser.
template<class Uart,class Startup> unsigned pollDisplay(Uart& uart,Startup& startup,uint64_t now,unsigned budget){
    startup.tick(now);unsigned n=0;
    while(n<budget){int b=uart.readByte();if(b<0)break;startup.byte(now,static_cast<uint8_t>(b));++n;}
    return n;
}
} // namespace
