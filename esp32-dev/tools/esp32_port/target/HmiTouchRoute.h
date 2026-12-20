#pragma once
// Proposed new HMI component map, not existing physical display IDs.
// Input-only; no pump start, storage or other actuator authority.
#include <cstdint>
namespace gaggia::target {
enum class TouchAction:uint8_t {None,Profiles,Manual,Settings,Weight,Volume,Time,Local,Online,Refresh,Minus5,Minus,Plus,Plus5,Off,Done,Flush,Home};
inline TouchAction touchRoute(uint8_t page,uint8_t id){
    constexpr TouchAction map[][6]={
        {TouchAction::Profiles,TouchAction::Manual,TouchAction::Settings,TouchAction::Weight,TouchAction::Volume,TouchAction::Time},
        {TouchAction::Local,TouchAction::Online,TouchAction::Refresh,TouchAction::Home},
        {TouchAction::Minus5,TouchAction::Minus,TouchAction::Plus,TouchAction::Plus5,TouchAction::Off,TouchAction::Done},
        {TouchAction::Flush,TouchAction::Home},{TouchAction::Home},{TouchAction::Home}};
    return page>=20&&page<=25&&id>=1&&id<=6?map[page-20][id-1]:TouchAction::None;
}
struct TouchIntent {TouchAction action=TouchAction::None;uint32_t context=0;};
class HmiTouchRoute {
public:
    static constexpr uint64_t MaxPressUs=2000000;
    bool confirm(uint8_t page,uint32_t context,bool onlineTab=false){
        invalidate();if(!context||context<=lastContext_||page<20||page>25)return false;
        lastContext_=context;context_=context;page_=page;online_=onlineTab;return true;
    }
    void invalidate(){context_=0;pressed_=false;}
    // Caller supplies confirmed page context and invalidates on reset/loss.
    // The surrounding decoder checks all three 0xff frame terminators.
    TouchIntent event(uint64_t now,uint8_t page,uint8_t component,uint8_t edge){
        if(!context_||page!=page_||edge>1){pressed_=false;return {};}
        auto action=touchRoute(page,component);
        if(action==TouchAction::None||(action==TouchAction::Refresh&&!online_)){pressed_=false;return {};}
        if(edge==1){pressed_=true;component_=component;pressAt_=now;return {};}
        bool match=pressed_&&component==component_&&now>=pressAt_&&now-pressAt_<=MaxPressUs;pressed_=false;
        return match?TouchIntent{action,context_}:TouchIntent{};
    }
private:
    uint32_t lastContext_=0,context_=0;uint8_t page_=0,component_=0;uint64_t pressAt_=0;bool pressed_=false,online_=false;
};
}
