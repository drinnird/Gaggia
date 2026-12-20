#pragma once
#include "../../target/ShotTrace.h"
#include <cmath>
#include <cstdint>
namespace gaggia::host::lcd_preview {
// Host-only read-only projection. No controller commands or UART bindings.
// Coordinates match the approved 320x240 display. Scale choices are display
// ranges, NOT operating limits. Out-of-range samples are marked unavailable.
constexpr int Width=320,Height=240,Left=23,Right=294,Top=39,Bottom=158;
constexpr uint64_t WindowUs=30000000;
enum Curve : unsigned {Pressure,Temperature,Flow,Yield,Water,Pump,Heat,CurveCount};
struct Dot {int16_t y=0;bool valid=false;};
struct Point {int16_t x=0;bool inWindow=false,gap=false;uint8_t phase=255;Dot curve[CurveCount]{};};
inline Dot project(float v,float low,float high,bool known){
    if(!known||!std::isfinite(v)||v<low||v>high)return {};
    return {static_cast<int16_t>(Bottom-std::lround((v-low)/(high-low)*(Bottom-Top))),true};
}
// Use non-overlapping 30-second pages. Exact boundary begins a new page.
// Finished summary at a boundary can retain last nonempty page via last point.
inline uint64_t pageStart(uint64_t elapsed){return elapsed-elapsed%WindowUs;}
inline Point point(const target::TracePoint& p,uint64_t start){
    Point out{};if(p.elapsedUs<start||p.elapsedUs-start>=WindowUs)return out;
    out.inWindow=true;out.x=static_cast<int16_t>(Left+((p.elapsedUs-start)*(Right-Left))/WindowUs);
    out.gap=bool(p.flags&target::TraceGap);out.phase=p.phase;
    out.curve[Pressure]=project(p.pressure,0,12,p.flags&target::TracePressure);
    out.curve[Temperature]=project(p.temp,85,100,p.flags&target::TraceTemp);
    out.curve[Flow]=project(p.flow,0,10,p.flags&target::TraceEstimate);
    out.curve[Yield]=project(p.weight,0,60,p.flags&target::TraceEstimate);
    out.curve[Water]=project(p.water,0,100,p.flags&target::TraceEstimate);
    out.curve[Pump]=project(p.pump,0,100,p.flags&target::TraceDemand);
    out.curve[Heat]=project(bool(p.flags&target::TraceHeatOn)?1.f:0.f,0,1,p.flags&target::TraceHeatKnown);
    return out;
}
inline bool connect(const Point& a,const Point& b,Curve c){return c<CurveCount&&a.inWindow&&b.inWindow&&!b.gap&&b.x>=a.x&&a.curve[c].valid&&b.curve[c].valid;}
}
