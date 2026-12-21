#include "../sdk_probe/src/native_nextion_service.h"
#include "ProfileSlotIo.h"
#include "FactoryProfiles.h"
#include <cassert>
#include <iostream>
#include <string>
using namespace gaggia::target;
namespace gaggia::target {
static HmiSlot<NativePanelRequest> requests;static HmiSlot<NativePanelReply> replies;static HmiSlot<RinsePanelRequest> rinseRequests;static HmiSlot<RinsePanelReply> rinseReplies;
HmiSlot<NativePanelRequest>& nativePanelRequests(){return requests;}
HmiSlot<NativePanelReply>& nativePanelReplies(){return replies;}
HmiSlot<RinsePanelRequest>& rinsePanelRequests(){return rinseRequests;}
HmiSlot<RinsePanelReply>& rinsePanelReplies(){return rinseReplies;}
static webbench::ScanSession scan;static std::string joinedName,joinedPass;static unsigned joins=0;
static RejoinState state=RejoinState::Idle;
const webbench::ScanSession& operationalWifiScan(){return scan;}
bool operationalWifiReady(){return state==RejoinState::Idle;}
bool operationalWifiDiscoveryReady(){return operationalWifiReady();}
static WifiSaveState saveState=WifiSaveState::Idle;static unsigned saves=0,forgets=0;
WifiSaveState operationalWifiSaveState(){return saveState;}
bool operationalWifiSaveAvailable(){return true;}
bool requestOperationalWifiSave(uint64_t,bool forget){if(forget)++forgets;else ++saves;return true;}
bool startOperationalWifiScan(uint64_t now){return scan.begin(now);}
bool startOperationalWifiJoin(uint64_t,uint64_t token,size_t index,std::string_view ssid,std::string_view pass){
    const auto* row=scan.row(token,index);if(!row||!row->supported||row->exactName()!=ssid||!lcd_preview::validWifiCredentials(ssid,pass))return false;
    joinedName=ssid;joinedPass=pass;++joins;state=RejoinState::Connecting;return true;
}
bool startOperationalManualWifiJoin(uint64_t,std::string_view ssid,std::string_view pass){if(!lcd_preview::validWifiCredentials(ssid,pass))return false;joinedName=ssid;joinedPass=pass;++joins;state=RejoinState::Connecting;return true;}
RejoinState operationalWifiJoinState(){return state;}
void cancelOperationalWifiJoin(uint64_t){state=RejoinState::Restoring;}
}
int main(){
    const PhaseLimits l{12,12,100,200,180000,85,98};ProfileLibrary bank(l,NativeFactoryProfiles,NativeFactoryCount);ProfileSelection select;ProfileApi api(bank,select,l,{20,1000000});
    ProfileSlotIo io("/nonexistent/gaggia-a","/nonexistent/gaggia-b");StopPreferenceService<ProfileSlotIo> stop(io);DisplayPreferenceService<ProfileSlotIo> prefs(io);NativePanelService panel;
    LiveTelemetry live{};live.committed=true;live.switchesReleased=true;live.view.mode=MachineMode::Idle;uint64_t now=1000000;
    const gaggia::webbench::ScanInput row{"My\"SSID",2412,-40,gaggia::lcd_preview::ScanAuth::Wpa2Psk};assert(scan.begin(now)&&scan.publish(scan.token(),&row,1));
    auto event=[&](uint32_t context,uint8_t page,uint8_t component){now+=10000;live.captured=now;assert(requests.put({now,context,page,component}));panel.poll(now,api,bank,stop,prefs,l,&live,nullptr,nullptr,{},{});NativePanelReply reply{};assert(replies.take(reply)&&reply.wire.ok);return std::string(reinterpret_cast<const char*>(reply.wire.bytes.data()),reply.wire.size);};
    assert(event(1,27,0).find("My?SSID")!=std::string::npos);
    assert(event(1,27,1).find("page 30")!=std::string::npos);
    assert(event(2,30,0).find("0 characters")!=std::string::npos);
    event(2,30,3); // uppercase
    for(unsigned i=0;i<8;++i)event(2,30,10+i);
    event(2,30,4); // punctuation
    auto frame=event(2,30,11);assert(frame.find("9 characters")!=std::string::npos&&frame.find("ABCDEFGH")==std::string::npos);
    assert(event(2,30,5).find("page 27")!=std::string::npos&&joins==1&&joinedName=="My\"SSID"&&joinedPass=="ABCDEFGH\"");
    state=RejoinState::Idle;event(3,27,0);event(3,27,1);event(4,30,0);event(4,30,10);
    // Reset/reconfirmation of same page must not retain credentials.
    assert(event(5,30,0).find("page 27")!=std::string::npos&&joins==1);
    event(6,27,0);event(6,27,1);event(7,30,0);live.switchesReleased=false;
    assert(event(7,30,10).find("page 27")!=std::string::npos&&joins==1);
    live.switchesReleased=true;event(8,27,0);event(8,27,1);event(9,30,0);now+=60000000;
    assert(event(9,30,0).find("page 27")!=std::string::npos&&joins==1);
    state=RejoinState::Connected;event(10,27,0);event(10,27,15);assert(saves==1);
    event(10,27,16);assert(forgets==0);event(10,27,16);assert(forgets==1);
    event(10,27,16);event(11,26,0);event(12,27,0);event(12,27,16);assert(forgets==1);
    state=RejoinState::Idle;event(13,27,0);assert(event(13,27,17).find("page 30")!=std::string::npos);
    assert(event(14,30,0).find("Enter network name")!=std::string::npos);event(14,30,10);event(14,30,11);event(14,30,5);
    for(unsigned i=0;i<8;++i)event(14,30,10+i);
    assert(event(14,30,5).find("page 27")!=std::string::npos&&joins==2&&joinedName=="ab"&&joinedPass=="abcdefgh");
    // R3: hardware-facing home state follows committed telemetry, never saved defaults.
    live.armedStopMode=AutoStopMode::None;live.armedStopValue=0;
    frame=event(20,20,0);assert(frame.find("home.volume.txt=\"--\"")!=std::string::npos&&frame.find("home.time.txt=\"--\"")!=std::string::npos);
    live.armedStopMode=AutoStopMode::Volume;live.armedStopValue=45;
    frame=event(20,20,0);assert(frame.find("home.volume.txt=\"45 mL\"")!=std::string::npos&&frame.find("volume.font=5")!=std::string::npos&&frame.find("home.time.txt=\"--\"")!=std::string::npos);
    live.armedStopMode=AutoStopMode::Time;live.armedStopValue=30;
    frame=event(20,20,0);assert(frame.find("home.time.txt=\"30 s\"")!=std::string::npos&&frame.find("time.font=5")!=std::string::npos&&frame.find("home.volume.txt=\"--\"")!=std::string::npos);
    live.committed=false;frame=event(20,20,0);assert(frame.find("home.time.txt=\"--\"")!=std::string::npos);live.committed=true;
    assert(event(20,20,3).find("page 33")!=std::string::npos);
    event(21,33,0);assert(event(21,33,2).find("page 26")!=std::string::npos);
    event(22,26,0);assert(event(22,26,7).find("page 33")!=std::string::npos);
    event(23,33,0);assert(event(23,33,3).find("page 34")!=std::string::npos);
    event(24,34,0);assert(event(24,34,1).find("page 33")!=std::string::npos);
    event(25,33,0);assert(event(25,33,4).find("page 27")!=std::string::npos);
    event(26,27,0);assert(event(26,27,11).find("page 33")!=std::string::npos);
    event(27,33,0);assert(event(27,33,1).find("page 20")!=std::string::npos);
    std::cout<<"PASS: R3 armed stop rendering, unavailable snapshot, and settings parent navigation.\n";
    std::cout<<"PASS: actual native panel service, exact SSID versus display alias, masked key entry, mode mapping, one-shot join, reset/release/timeout wiping.\n";
}
