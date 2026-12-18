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
}
