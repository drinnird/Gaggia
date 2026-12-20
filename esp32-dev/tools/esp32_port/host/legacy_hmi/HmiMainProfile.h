#pragma once
#include "../../target/LegacyProgram.h"
namespace gaggia::target {
// Legacy page 3 fields in wire order: enable, type (0 pressure/1 flow),
// start/end in tenths, slope seconds, curve enum, restriction in tenths.
// A single conventional phase, or a marked final extraction phase in a
// conventional sequence. Never reinterpret an arbitrary native phase.
inline bool hmiMainIndex(const Program& p,size_t& i){
    if(!p.count||p.count>Program::Capacity||p.adaptive.enabled())return false;
    i=p.count-1;
    if(i){if(!p.phases[i].meta.preinfusionFinished)return false;for(size_t j=0;j<p.count;++j){const auto& m=p.phases[j].meta;if(m.preinfusionTarget||m.multiFlowStart||m.transitionFlowStart||m.reduceRisingFlow)return false;}}
    return true;
}
struct HmiMainFields {std::array<uint32_t,7> value{};};
inline bool projectHmiMain(const Program& p,HmiMainFields& out){
    size_t i=0;if(!hmiMainIndex(p,i))return false;
    const auto& x=p.phases[i];const auto& m=x.meta;
    if(m.soakEnabled||m.reduceRisingFlow||m.preinfusionTarget||m.multiFlowStart||m.transitionFlowStart||x.start<0||x.end<0||x.restriction<0||x.transitionMs%1000||x.transitionMs>65000||unsigned(x.curve)>4)return false;
    auto tenth=[](float v,uint32_t& n){if(!std::isfinite(v)||v<0||v>1000)return false;n=uint32_t(std::round(v*10));return float(n)/10==v;};
    HmiMainFields f{};f.value[0]=1;f.value[1]=m.pressureMode?0:1;f.value[4]=x.transitionMs/1000;f.value[5]=unsigned(x.curve);
    if(!tenth(x.start,f.value[2])||!tenth(x.end,f.value[3])||!tenth(x.restriction,f.value[6]))return false;
    out=f;return true;
}
inline bool editHmiMain(Program& p,const HmiMainFields& in){
    HmiMainFields before{};if(!projectHmiMain(p,before))return false;
    const auto& v=in.value;
    // Type/enable changes need full recipe conversion; never reinterpret units.
    if(v[0]!=1||v[1]!=before.value[1]||v[2]>10000||v[3]>10000||v[4]>65||v[5]>4||v[6]>10000)return false;
    size_t i=0;if(!hmiMainIndex(p,i))return false;
    auto& x=p.phases[i];x.start=float(v[2])/10;x.end=float(v[3])/10;x.transitionMs=v[4]*1000;x.curve=static_cast<Curve>(v[5]);x.restriction=float(v[6])/10;return true;
}
// Explicit phase roles: initial preinfusion, optional marked soak, and
// final marked extraction. Exclude predictive metadata coupling rather than
// quietly change estimator semantics. Native advanced recipes remain web-only.
struct HmiPhaseFields {std::array<uint32_t,9> value{};};
inline constexpr const char* HmiPiNames[]={"piState","piFlowState","pi.piTime.val","pi.piFlow.val","pi.piBar.val","pi.piPumped.val","piRPressure","pi.piAbove.val"};
inline constexpr const char* HmiSoakNames[]={"skState","sk.skTime.val","sk.skBar.val","sk.skFlow.val","sk.skBelow.val","sk.skAbv.val","sk.skWAbv.val","sk.skRamp.val","skCrv"};
inline constexpr const char* HmiTransitionNames[]={"paState","paType","tp.tStart.val","tp.tEnd.val","tp.tHold.val","tp.hLim.val","tp.tSlope.val","paCrv","tp.tLim.val"};
inline size_t hmiPhaseFieldCount(int page){return page==1?8:page==2||page==12?9:0;}
inline const char* hmiPhaseField(int page,size_t i){if(i>=hmiPhaseFieldCount(page))return nullptr;return page==1?HmiPiNames[i]:page==2?HmiSoakNames[i]:HmiTransitionNames[i];}
inline bool hmiPhaseMeta(const Program& p){
    if(!p.count||p.count>Program::Capacity||p.adaptive.enabled())return false;
    for(size_t i=0;i<p.count;++i){const auto& m=p.phases[i].meta;if(m.preinfusionTarget||m.multiFlowStart||m.transitionFlowStart||m.reduceRisingFlow)return false;}return true;
}
inline bool hmiExact(float x,uint32_t& v,unsigned factor=10){if(!std::isfinite(x)||x<0||x>1000)return false;v=uint32_t(std::round(x*factor));return float(v)/factor==x;}
inline bool hmiOptional(float x,uint32_t& v,unsigned factor=10){if(x==-1){v=0;return true;}return x>0&&hmiExact(x,v,factor)&&v>0;}
inline bool hmiSeconds(int32_t ms,uint32_t& v){if(ms<=0||ms>65000||ms%1000)return false;v=uint32_t(ms/1000);return true;}
inline bool hmiConstant(const PhaseSpec& x){return x.curve==Curve::Instant&&!x.transitionMs&&(x.start==-1||x.start==x.end);}
inline bool hmiTimedOnly(const PhaseStops& s){return s.pressureAbove==-1&&s.pressureBelow==-1&&s.flowAbove==-1&&s.flowBelow==-1&&s.weight==-1&&s.water==-1;}
// Only explicit PI/soak and optional transition hold+ramp layouts, with no
// ambiguous extra phases or synthetic basket-prefill. The final phase must
// identify extraction. No native role is created merely by visiting a page.
struct HmiLayout {size_t pi=Program::Capacity,soak=Program::Capacity,hold=Program::Capacity,ramp=Program::Capacity;};
inline bool hmiLayout(const Program& p,HmiLayout& out){
    if(!hmiPhaseMeta(p)||p.count<2||p.count>5||!p.phases[p.count-1].meta.preinfusionFinished||p.phases[p.count-1].meta.soakEnabled)return false;
    HmiLayout l{};size_t i=0,last=p.count-1;
    if(!p.phases[i].meta.preinfusionFinished&&!p.phases[i].meta.soakEnabled){l.pi=i++;}
    if(i<last&&!p.phases[i].meta.preinfusionFinished&&p.phases[i].meta.soakEnabled)l.soak=i++;
    const size_t remain=last-i;if(remain>2)return false;
    if(remain==2)l.hold=i++;
    if(remain)l.ramp=i++;
    for(size_t j=l.hold;j<last&&j<Program::Capacity;++j)if(!p.phases[j].meta.preinfusionFinished||p.phases[j].meta.soakEnabled)return false;
    if(l.ramp<Program::Capacity&&(!p.phases[l.ramp].meta.preinfusionFinished||p.phases[l.ramp].meta.soakEnabled))return false;
    out=l;return i==last;
}
inline bool projectHmiPhase(const Program& p,int page,HmiPhaseFields& out){
    HmiLayout l{};if(!hmiLayout(p,l))return false;HmiPhaseFields f{};auto& v=f.value;v[0]=1;
    if(page==1&&l.pi<Program::Capacity){const auto& x=p.phases[l.pi];const auto& s=x.stop;
        if(!hmiConstant(x)||s.pressureBelow!=-1||s.flowAbove!=-1||s.flowBelow!=-1||!hmiSeconds(s.timeMs,v[2])||!hmiOptional(s.water,v[5],1)||!hmiOptional(s.weight,v[7]))return false;
        const float pressure=x.meta.pressureMode?x.end:x.restriction,flow=x.meta.pressureMode?x.restriction:x.end;
        if(!hmiExact(pressure,v[4])||!v[4]||!hmiExact(flow,v[3])||!v[3]||(s.pressureAbove!=-1&&s.pressureAbove!=pressure))return false;
        v[1]=x.meta.pressureMode?0:1;v[6]=s.pressureAbove!=-1;
    }else if(page==2&&l.soak<Program::Capacity){const auto& x=p.phases[l.soak];const auto& s=x.stop;
        if(!hmiConstant(x)||s.water!=-1||s.flowAbove!=-1||s.flowBelow!=-1||!hmiSeconds(s.timeMs,v[1])||!hmiOptional(s.pressureBelow,v[4])||!hmiOptional(s.pressureAbove,v[5])||!hmiOptional(s.weight,v[6]))return false;
        if(x.meta.pressureMode&&x.end>0){if(!hmiExact(x.end,v[2])||!hmiExact(x.restriction,v[3])||!v[3])return false;}
        else if(!x.meta.pressureMode&&x.end>0){if(x.restriction!=-1||!hmiExact(x.end,v[3]))return false;}
        else if(!x.meta.pressureMode||x.end!=-1||x.restriction!=-1||x.start!=-1)return false;
        // An implicit PI-to-extraction ramp has no lossless role in this layout.
        // Preserve it via web; allow only zero ramp on this legacy soak page.
        v[7]=0;v[8]=unsigned(Curve::Instant);
    }else if(page==12&&l.ramp<Program::Capacity){const auto& x=p.phases[l.ramp];
        if(!hmiTimedOnly(x.stop)||!hmiSeconds(x.stop.timeMs,v[6])||x.transitionMs!=uint32_t(x.stop.timeMs)||!hmiExact(x.start,v[2])||!v[2]||!hmiExact(x.end,v[3])||!hmiExact(x.restriction,v[8])||unsigned(x.curve)>3)return false;
        v[1]=x.meta.pressureMode?0:1;v[7]=unsigned(x.curve);
        if(l.hold<Program::Capacity){const auto& h=p.phases[l.hold];if(!hmiConstant(h)||!hmiTimedOnly(h.stop)||h.meta.pressureMode!=x.meta.pressureMode||h.end!=x.start||!hmiSeconds(h.stop.timeMs,v[4])||!hmiOptional(h.restriction,v[5]))return false;}
    }else return false;
    out=f;return true;
}
inline bool editHmiPhase(Program& p,int page,const HmiPhaseFields& fields){
    HmiLayout l{};HmiPhaseFields before{};if(!hmiLayout(p,l)||!projectHmiPhase(p,page,before))return false;
    const auto& v=fields.value;for(size_t i=0;i<v.size();++i)if(v[i]>10000||(i>=hmiPhaseFieldCount(page)&&v[i]))return false;
    if(v[0]!=1)return false;
    auto sec=[](uint32_t s){return s>0&&s<=65;};auto tenth=[](uint32_t n){return float(n)/10;};auto opt=[&](uint32_t n){return n?tenth(n):-1.f;};
    // Edit a private program at the API boundary. Preserve every unrelated
    // field, phase, global stop and temperature. Validate before publication.
    if(page==1){if(v[1]!=before.value[1]||!sec(v[2])||!v[3]||!v[4]||v[6]>1)return false;
        auto& x=p.phases[l.pi];const float end=tenth(x.meta.pressureMode?v[4]:v[3]);if(x.start!=-1)x.start=end;x.end=end;x.restriction=tenth(x.meta.pressureMode?v[3]:v[4]);x.stop.timeMs=int32_t(v[2]*1000);x.stop.water=v[5]?float(v[5]):-1;x.stop.pressureAbove=v[6]?tenth(v[4]):-1;x.stop.weight=opt(v[7]);
    }else if(page==2){if(!sec(v[1])||v[7]||v[8]!=unsigned(Curve::Instant))return false;
        auto& x=p.phases[l.soak];if((v[2]>0)!=(before.value[2]>0)||(v[3]>0)!=(before.value[3]>0))return false;
        if(v[2]||v[3]){const float end=tenth(x.meta.pressureMode?v[2]:v[3]);if(x.start!=-1)x.start=end;x.end=end;if(x.meta.pressureMode)x.restriction=tenth(v[3]);}x.stop.timeMs=int32_t(v[1]*1000);x.stop.pressureBelow=opt(v[4]);x.stop.pressureAbove=opt(v[5]);x.stop.weight=opt(v[6]);
    }else if(page==12){if(v[1]!=before.value[1]||!v[2]||!sec(v[6])||v[7]>3||(v[4]>0)!=(before.value[4]>0)||(!v[4]&&v[5])||(v[4]&&!sec(v[4])))return false;
        auto& x=p.phases[l.ramp];x.start=tenth(v[2]);x.end=tenth(v[3]);x.restriction=tenth(v[8]);x.transitionMs=v[6]*1000;x.stop.timeMs=int32_t(x.transitionMs);x.curve=Curve(v[7]);
        if(l.hold<Program::Capacity){auto& h=p.phases[l.hold];if(h.start!=-1)h.start=x.start;h.end=x.start;h.restriction=opt(v[5]);h.stop.timeMs=int32_t(v[4]*1000);}
    }else return false;
    HmiPhaseFields after{};return projectHmiPhase(p,page,after)&&after.value==v;
}
inline constexpr const char* HmiMainNames[]={"ppState","ppType","pf.pStart.val","pf.pEnd.val","pf.pSlope.val","pfCrv","pf.pLim.val"};
}
