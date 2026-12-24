#include "GraphProjection.h"
#include <cassert>
#include <iostream>
#include <limits>
using namespace gaggia::host::lcd_preview;
using namespace gaggia::target;
int main(){
    unsigned checks=0;
    for(uint64_t t=0;t<180000000;t+=200000){
        TracePoint p{};p.elapsedUs=t;p.pressure=9;p.temp=93;p.flow=2.5;p.weight=30;p.water=40;p.pump=65;p.phase=2;
        for(unsigned flags=0;flags<128;++flags){
            p.flags=static_cast<uint8_t>(flags);auto q=point(p,pageStart(t));assert(q.inWindow&&q.x>=Left&&q.x<=Right&&q.phase==2&&q.gap==bool(flags&TraceGap));
            assert(q.curve[Pressure].valid==bool(flags&TracePressure));assert(q.curve[Temperature].valid==bool(flags&TraceTemp));
            for(auto c:{Flow,Yield,Water})assert(q.curve[c].valid==bool(flags&TraceEstimate));
            assert(q.curve[Pump].valid==bool(flags&TraceDemand));assert(q.curve[Heat].valid==bool(flags&TraceHeatKnown));
            for(auto d:q.curve)if(d.valid)assert(d.y>=Top&&d.y<=Bottom);
            if(q.gap)assert(!connect(q,q,Pressure));
            ++checks;
        }
    }
    TracePoint p{};p.flags=TracePressure|TraceTemp|TraceEstimate|TraceDemand|TraceHeatKnown;p.elapsedUs=WindowUs;p.pressure=std::numeric_limits<float>::quiet_NaN();p.temp=101;p.flow=-1;p.water=std::numeric_limits<float>::infinity();p.weight=-1;p.pump=101;
    assert(!point(p,0).inWindow);auto q=point(p,WindowUs);assert(q.inWindow&&q.x==Left);for(unsigned c=0;c<Heat;++c)assert(!q.curve[c].valid);assert(q.curve[Heat].valid&&q.curve[Heat].y==Bottom);p.flags|=TraceHeatOn;assert(point(p,WindowUs).curve[Heat].y==Top);
    assert(project(0,0,12,true).y==Bottom&&project(12,0,12,true).y==Top);assert(pageStart(UINT64_MAX)<=UINT64_MAX);assert(!point(p,UINT64_MAX).inWindow);
    std::cout<<"Host-only LCD 320x240 projection: "<<checks<<" timestamp/validity combinations, bounds, gaps, missing/nonfinite samples and page rollover passed. No controller or HMI execution.\n";
}
