#pragma once
// Read-only bench output. Caller confirms the display page and clears the plot
// before replay. No second recorder, interpolation, UART or actuator authority.
#include "HmiPageWire.h"
#include "MonitorApi.h"
#include "../host/lcd_preview/GraphProjection.h"
namespace gaggia::target {
struct HmiGraphBatch {HmiPageWire wire{};uint64_t next=0;bool done=false;};
// Read the predecessor and point in one service-owner snapshot. An overwritten
// predecessor is a discontinuity; never join across a gap or window boundary.
inline HmiGraphBatch graphWire(const TracePage& page,uint64_t id,uint64_t ordinal,uint64_t start,uint8_t curves){
    using namespace gaggia::host::lcd_preview;
    HmiGraphBatch result{};auto& out=result.wire;
    auto fail=[&](){out.ok=false;out.size=0;return result;};
    const auto& s=page.summary;
    if(!id||s.id!=id||start%WindowUs||curves&0x80||!curves||page.count>TracePageCapacity||s.discarded>UINT64_MAX-s.count||ordinal<s.discarded||ordinal>s.discarded+s.count)return fail();
    result.next=ordinal;
    if(ordinal==s.discarded+s.count){result.done=true;return result;}
    const uint64_t first=ordinal==s.discarded?ordinal:ordinal-1;
    if(page.first!=first||page.count<(ordinal==first?1u:2u)||page.count>s.discarded+s.count-first)return fail();
    const auto& p=page.points[ordinal-first];
    if(ordinal==UINT64_MAX)return fail();
    result.next=ordinal+1;result.done=result.next==s.discarded+s.count;
    if(first==ordinal)return result;
    const auto& prev=page.points[0];
    if(prev.elapsedUs>=p.elapsedUs||p.elapsedUs-prev.elapsedUs>ShotTrace<1>::PeriodUs*2)return result;
    const auto a=point(prev,start),b=point(p,start);
    constexpr uint16_t colors[]={0x7DDF,0xF46F,0x8653,0xEE4E,0x4E9F,0xBDF7,0xFBA0};
    for(unsigned c=0;c<CurveCount;++c){
        if(!(curves&(1u<<c))||!connect(a,b,static_cast<gaggia::host::lcd_preview::Curve>(c)))continue;
        char cmd[64]{};const int n=std::snprintf(cmd,sizeof cmd,"line %d,%d,%d,%d,%u",int(a.x),int(a.curve[c].y),int(b.x),int(b.curve[c].y),unsigned(colors[c]));
        if(n<=0||size_t(n)>=sizeof cmd||size_t(n)+3>out.bytes.size()-out.size)return fail();
        for(int j=0;j<n;++j)out.bytes[out.size++]=uint8_t(cmd[j]);
        for(int j=0;j<3;++j)out.bytes[out.size++]=0xff;
    }
    return result;
}
// Exact decimal input, full uint64 shot/cursor/time, seven-bit curve mask.
struct HmiGraphRequest {uint64_t id=0,ordinal=0,start=0;uint8_t curves=0;};
inline bool parseGraphRequest(std::string_view s,HmiGraphRequest& out){
    out={};uint64_t v[4]{};
    for(unsigned i=0;i<4;++i){auto p=s.find(' ');if((i==3)!=(p==s.npos))return false;auto t=s.substr(0,p);if(t.empty()||t.size()>20||(t.size()>1&&t.front()=='0'))return false;
        for(char c:t){if(c<'0'||c>'9'||v[i]>(UINT64_MAX-unsigned(c-'0'))/10)return false;v[i]=v[i]*10+unsigned(c-'0');}if(i<3)s.remove_prefix(p+1);}
    if(!v[0]||v[2]%gaggia::host::lcd_preview::WindowUs||!v[3]||v[3]>127)return false;
    out={v[0],v[1],v[2],uint8_t(v[3])};return true;
}
}
