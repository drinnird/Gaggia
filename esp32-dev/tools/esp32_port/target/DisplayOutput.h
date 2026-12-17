#pragma once
#include "MachineShadow.h"
#include <array>
#include <cstdio>
#include <cstring>
namespace gaggia::target {
// Fixed, trusted popup commands only. No imported/user strings. A single
// bounded pair of Nextion frames; partial UART writes resume at exact offset.
// Popup auto-return remains the existing HMI's responsibility.
struct PopupFrame {std::array<uint8_t,96> bytes{}; size_t size=0;};
inline PopupFrame popupFrame(const MachineView& v){
    const char* msg=nullptr;char countdown[32]{};
    if(v.mode==MachineMode::Critical)msg="Controller fault";
    else if(v.mode==MachineMode::Recover)msg="Sensor error";
    else if(v.relief.highIdlePressure&&(v.mode==MachineMode::Idle||v.mode==MachineMode::WaitRelease||v.mode==MachineMode::ShotComplete||v.mode==MachineMode::WaitBrewRelease))msg="High boiler pressure";
    else if(v.notice!=ReleaseNotice::None)msg=noticeText(v.notice);
    else if(v.steamTimedOut)msg="Turn steam switch OFF";
    else if(v.relief.active)msg="Relieving Pressure...";
    else if(v.relief.countdown>=0&&v.relief.countdown<=3){std::snprintf(countdown,sizeof countdown,"Relieving pressure in: %d",v.relief.countdown);msg=countdown;}
    if(!msg)return {};
    PopupFrame f;constexpr char prefix[]="popupMSG.t0.txt=\"", page[]="page popupMSG";
    auto add=[&](const char* p){while(*p)f.bytes[f.size++]=uint8_t(*p++);};
    auto end=[&](){for(int i=0;i<3;++i)f.bytes[f.size++]=0xff;};
    add(prefix);add(msg);add("\"");end();add(page);end();return f;
}
class PopupOutput {
public:
    // Writer accepts at most n bytes, returns the count actually queued.
    // No catch-up queue; latest state wins after any partial frame completes.
    template<class Write> void step(uint64_t now,const MachineView& v,Write&& write){
        const auto wanted=popupFrame(v);
        // If no byte has left the FIFO, replace obsolete work immediately.
        if(pending_.size&&!offset_)pending_=wanted;
        if(!pending_.size){
            if(!wanted.size)return;
            if(haveSent_&&(now<lastAt_||now-lastAt_<1150000))return;
            // Existing popup auto-dismisses, so repeat persistent messages
            // at the legacy rate; never send a backlog of old countdowns.
            pending_=wanted;offset_=0;
        }
        const size_t n=pending_.size-offset_;const size_t sent=write(pending_.bytes.data()+offset_,n);
        if(sent>n)return;
        offset_+=sent;
        if(offset_==pending_.size){pending_={};offset_=0;lastAt_=now;haveSent_=true;}
    }
private:
    PopupFrame pending_{};size_t offset_=0;uint64_t lastAt_=0;bool haveSent_=false;
};
}
