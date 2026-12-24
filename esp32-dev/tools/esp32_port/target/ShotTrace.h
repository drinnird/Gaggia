#pragma once
#include "LiveTelemetry.h"
#include <array>
#include <algorithm>
#include <cstdio>
#include <cstring>
namespace gaggia::target {
// Core-0 service-owner only. Bounded RAM, no flash, locks or controller calls.
// Sample slots select the newest real observation: never interpolate, replay,
// or force an espresso to stop when history capacity is exceeded.
enum TraceFlag : uint8_t { TracePressure=1, TraceTemp=2, TraceEstimate=4, TraceDemand=8, TraceGap=16, TraceHeatKnown=32, TraceHeatOn=64 };
// Read-only logical heater request, never measured heater current or duty cycle.
// An expired/future grant is unknown, not off. A committed denied grant is off.
inline bool logicalHeatKnown(const control::Grant& g,uint64_t at){return !g.allowed||(g.issued<=at&&at<g.expires);}
struct TracePoint {
    uint64_t elapsedUs=0;
    float pressure=0,temp=0,flow=0,weight=0,water=0;
    uint8_t pump=0,phase=255,flags=0;
};
struct TraceSummary {
    uint64_t id=0,elapsedUs=0,discarded=0,missedSlots=0,lastObserved=0;
    size_t count=0;ShotEnd end=ShotEnd::None;bool manual=false,lateStart=false,finalEstimateAvailable=false;
    float finalWeight=0,finalWater=0;
    uint32_t recipeId=0,recipeRevision=0;bool adaptive=false;
};
template<size_t Capacity> class ShotTrace {
    static_assert(Capacity>0,"nonempty history required");
public:
    static constexpr uint64_t PeriodUs=200000;
    void consume(uint64_t now,const LiveTelemetry& s){
        if(!displayFresh(now,s)||!s.shotId||(seen_&&s.captured<=lastCapture_))return;
        if(s.shotId<summary_.id||(s.shotId==summary_.id&&summary_.end!=ShotEnd::Running))return;
        if(s.shotId!=summary_.id){
            // Most recent shot only. If first seen after completion, retain
            // its summary without inventing any samples.
            summary_={};summary_.id=s.shotId;summary_.manual=s.manual;summary_.recipeId=s.source.recipeId;summary_.recipeRevision=s.source.recipeRevision;summary_.adaptive=s.source.adaptive;summary_.lateStart=s.shotUs!=0||!s.shotRunning;
            summary_.end=ShotEnd::Running;head_=0;haveSlot_=false;
        }else if(s.shotUs<summary_.elapsedUs)return;
        seen_=true;lastCapture_=s.captured;summary_.elapsedUs=s.shotUs;summary_.lastObserved=s.captured;
        if(!s.shotRunning){summary_.end=s.shotEnd==ShotEnd::Running||s.shotEnd==ShotEnd::None?ShotEnd::Unknown:s.shotEnd;
            if(s.shotAvailable&&s.shot.valid&&std::isfinite(s.shot.weight)&&std::isfinite(s.shot.water)&&s.shot.water>=0){summary_.finalEstimateAvailable=true;summary_.finalWeight=s.shot.weight;summary_.finalWater=s.shot.water;}
            return;}
        if(!s.committed||s.shotEnd!=ShotEnd::Running)return;
        const uint64_t slot=s.shotUs/PeriodUs;
        if(haveSlot_&&slot<=lastSlot_)return;
        TracePoint p{};p.elapsedUs=s.shotUs;p.phase=s.phase;
        const uint64_t missed=haveSlot_?slot-lastSlot_-1:slot;
        if(missed||(!haveSlot_&&summary_.lateStart)){p.flags|=TraceGap;summary_.missedSlots+=missed;}
        lastSlot_=slot;haveSlot_=true;
        // Fresh at capture, not at delayed delivery; store capture-time sample.
        if(displaySample(s.captured,s.pressure,s.pressureAge)){p.flags|=TracePressure;p.pressure=s.pressure.value;}
        if(displaySample(s.captured,s.temperature,s.tempAge)){p.flags|=TraceTemp;p.temp=displayedTemperature(s);}
        if(s.shotAvailable&&s.shot.valid&&std::isfinite(s.shot.flow)&&s.shot.flow>=0&&std::isfinite(s.shot.weight)&&std::isfinite(s.shot.water)&&s.shot.water>=0){p.flags|=TraceEstimate;p.flow=s.shot.flow;p.weight=s.shot.weight;p.water=s.shot.water;}
        // Logical demand only, not a measured physical activation.
        const auto& grant=s.view.grant;
        if(logicalHeatKnown(grant,s.captured)){p.flags|=TraceHeatKnown;if(grant.allowed&&grant.demand.heat)p.flags|=TraceHeatOn;}
        if(!grant.allowed){p.flags|=TraceDemand;p.pump=0;}
        else if(grant.issued<=s.captured&&s.captured<grant.expires&&std::isfinite(grant.demand.pump)&&grant.demand.pump>=0&&grant.demand.pump<=100){p.flags|=TraceDemand;p.pump=static_cast<uint8_t>(grant.demand.pump);}
        if(summary_.count==Capacity){points_[head_]=p;head_=wrap(head_+1);++summary_.discarded;}
        else {points_[wrap(head_+summary_.count)]=p;++summary_.count;}
    }
    TraceSummary summary()const{return summary_;}
    bool point(size_t index,TracePoint& out)const{if(index>=summary_.count)return false;out=points_[wrap(head_+index)];return true;}
    // Absolute ordinal + shot ID avoids mixing records during paged export.
    // A stale or overwritten cursor fails, rather than returning another point.
    bool pointByOrdinal(uint64_t id,uint64_t ordinal,TracePoint& out)const{
        if(!id||id!=summary_.id||ordinal<summary_.discarded||ordinal-summary_.discarded>=summary_.count)return false;
        return point(static_cast<size_t>(ordinal-summary_.discarded),out);
    }
    // All bounds checked before copying. At most two contiguous copies even
    // when a page crosses the physical ring boundary; no per-point lookup.
    bool copyRange(uint64_t id,uint64_t ordinal,TracePoint* out,size_t count)const{
        if(!id||id!=summary_.id||ordinal<summary_.discarded||ordinal-summary_.discarded>summary_.count)return false;
        const auto offset=static_cast<size_t>(ordinal-summary_.discarded);
        if(count>summary_.count-offset||(count&&!out))return false;
        if(!count)return true;
        const size_t first=wrap(head_+offset),run=std::min(count,Capacity-first);
        std::copy_n(points_.data()+first,run,out);
        if(run<count)std::copy_n(points_.data(),count-run,out+run);
        return true;
    }
private:
    static constexpr size_t wrap(size_t i){return i<Capacity?i:i-Capacity;}
    std::array<TracePoint,Capacity> points_{};TraceSummary summary_{};size_t head_=0;uint64_t lastSlot_=0,lastCapture_=0;bool haveSlot_=false,seen_=false;
};
// Bounded one-row CSV encoder for a future service. Empty means unavailable,
// not a fabricated zero. Call only from a service owner, in C numeric locale.
inline constexpr char TraceCsvHeader[]="elapsed_us,pressure_bar,temperature_c,estimated_flow_ml_s,estimated_weight_g,estimated_water_ml,logical_pump_pct,phase_index,gap_before\n";
inline bool traceCsv(const TracePoint& p,char* out,size_t cap){
    if(!out||!cap)return false;
    char a[24]{},b[24]{},c[24]{},d[24]{},e[24]{},pump[8]{},phase[8]{};
    auto fmt=[](char* dest,float v){if(!std::isfinite(v)||std::fabs(v)>1000000)return false;int n=std::snprintf(dest,24,"%.3f",double(v));return n>0&&n<24;};
    if(((p.flags&TracePressure)&&!fmt(a,p.pressure))||((p.flags&TraceTemp)&&!fmt(b,p.temp))||((p.flags&TraceEstimate)&&(!fmt(c,p.flow)||!fmt(d,p.weight)||!fmt(e,p.water)))){out[0]=0;return false;}
    if(p.flags&TraceDemand){if(p.pump>100){out[0]=0;return false;}std::snprintf(pump,sizeof pump,"%u",unsigned(p.pump));}
    if(p.phase!=255)std::snprintf(phase,sizeof phase,"%u",unsigned(p.phase));
    int n=std::snprintf(out,cap,"%llu,%s,%s,%s,%s,%s,%s,%s,%u\n",static_cast<unsigned long long>(p.elapsedUs),a,b,c,d,e,pump,phase,unsigned(bool(p.flags&TraceGap)));
    if(n<=0||size_t(n)>=cap){out[0]=0;return false;}return true;
}
}
