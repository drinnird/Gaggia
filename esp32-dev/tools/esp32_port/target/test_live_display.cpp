#include "LiveDisplay.h"
#include <cassert>
#include <iostream>
#include <string>
#include <limits>
using namespace gaggia::target;
static const std::string end="\xff\xff\xff";
static std::string str(const DisplayBatch& b){return {reinterpret_cast<const char*>(b.bytes.data()),b.size};}
static bool has(const std::string& b,const std::string& s){return b.find(s+end)!=std::string::npos;}
static void page(LiveDisplay& d,uint64_t t,uint8_t p){for(uint8_t b:{uint8_t(0x66),p,uint8_t(0xff),uint8_t(0xff),uint8_t(0xff)})d.byte(t,b);}
int main(){
    const gaggia::control::Policy policy{1,170,-.2f,12,150000,30000,20000,20000,180000000};
    TelemetryCapture c;MachineInput in{};MachineView v{};ShotEstimate e{};uint64_t t=1000000;
    in.pressure={8.95f,t,true};in.temperature={93.75f,t,true};v.mode=MachineMode::Brew;e.valid=true;e.flow=2.35f;e.weight=18.7f;e.water=25;
    auto snap=c.capture(t,v,in,e,policy,true);
    assert(snap.shotRunning&&snap.shotAvailable&&snap.shotUs==0&&snap.pressure.time==t);
    auto graph=str(liveBatch(t,snap,9));assert(has(graph,"currentTemp=93")&&has(graph,"dE.val=7")&&has(graph,"pressure.val=89")&&has(graph,"flow.val=23")&&has(graph,"weight.txt=\"18.7g\"")&&has(graph,"timerState=1"));
    auto home=str(liveBatch(t,snap,0));assert(!has(home,"weight.txt=\"18.7g\"")&&home.find("flow.val")==std::string::npos);
    auto settings=str(liveBatch(t,snap,7));assert(settings.find("pressure.val")==std::string::npos&&settings.find("dE.val")==std::string::npos&&settings.find("flow.val")==std::string::npos);
    assert(!liveBatch(t,snap,-1).size&&!liveBatch(t+500001,snap,9).size&&!liveBatch(t-1,snap,9).size);
    auto aged=str(liveBatch(t+30001,snap,9));assert(aged.find("pressure.val")==std::string::npos&&has(aged,"currentTemp=93"));
    auto stale=str(liveBatch(t+150001,snap,9));assert(stale.find("currentTemp")==std::string::npos);
    auto invalid=in;invalid.pressure.valid=false;invalid.temperature.value=std::numeric_limits<float>::quiet_NaN();e.weight=std::numeric_limits<float>::infinity();
    auto bad=c.capture(t+1,v,invalid,e,policy,true);assert(!bad.pressure.valid&&!bad.temperature.valid&&!bad.shotAvailable);
    e.weight=18.7f;in.pressure.time=t+2000000;in.temperature.time=t+2000000;auto later=c.capture(t+2000000,v,in,e,policy,true);assert(later.shotUs==2000000&&later.shotAvailable);
    v.mode=MachineMode::ShotComplete;e.valid=false;auto finished=c.capture(t+2100000,v,in,e,policy,true);assert(finished.shotAvailable&&!finished.shotRunning&&finished.shotUs==2100000);
    v.mode=MachineMode::Brew;auto next=c.capture(t+2200000,v,in,e,policy,true);assert(next.shotRunning&&!next.shotAvailable&&next.shotUs==0);assert(has(str(liveBatch(t+2200000,next,9)),"weight.txt=\"--\""));assert(!has(str(liveBatch(t+2200000,next,0)),"weight.txt=\"--\""));
    v.mode=MachineMode::Critical;auto rejected=c.capture(t+2200001,v,in,e,policy,false);assert(!rejected.pressure.valid&&!rejected.shotAvailable&&rejected.view.mode==MachineMode::Critical);
    // Standard fixed-length numeric/touch frames can contain FF bytes; do not
    // interpret their payloads as page reports. A corrupt packet must not set page.
    LiveDisplay d;page(d,t,9);assert(d.page(t)==9&&d.page(t+1500001)==-1);
    for(uint8_t b:{0x71,0x66,0x00,0xff,0xff,0xff,0xff,0xff}){d.byte(t,b);}
    assert(d.page(t)==9);
    for(uint8_t b:{0x65,0x66,0x00,0x01,0xff,0xff,0xff}){d.byte(t,b);}
    assert(d.page(t)==9);
    for(uint8_t b:{0x66,0x04,0xff,0x00,0xff,0xff,0xff}){d.byte(t,b);}
    assert(d.page(t)==9);
    for(uint8_t b:{0x88,0xff,0xff,0xff}){d.byte(t,b);}
    assert(d.page(t)==-1);page(d,t+1,4);assert(d.page(t+1)==4);
    // Exercise every short-write boundary of the live packet and urgent popup
    // while a telemetry packet is partially queued. All frames stay serialized.
    unsigned cases=0;auto expected=graph;const auto popup=popupFrame(rejected.view);const std::string msg(reinterpret_cast<const char*>(popup.bytes.data()),popup.size);
    for(size_t chunk=1;chunk<=expected.size();++chunk){
        LiveDisplay link;page(link,t,9);std::string wire;
        auto sink=[&](const uint8_t* p,size_t n){n=std::min(n,chunk);wire.append(reinterpret_cast<const char*>(p),n);return n;};
        for(size_t i=0;i<16;++i)link.step(t,&snap,sink); // query + partial/full live
        auto alert=snap;alert.view.mode=MachineMode::Critical;
        for(size_t i=0;i<expected.size()+msg.size()+10;++i)link.step(t,&alert,sink);
        assert(wire=="sendme"+end+expected+msg);++cases;
    }
    // A completely blocked write is replaced rather than sending old telemetry.
    {LiveDisplay link;page(link,t,9);std::string wire;auto sink=[&](const uint8_t* p,size_t n){wire.append(reinterpret_cast<const char*>(p),n);return n;};link.step(t,&snap,sink);link.step(t,&snap,[](const uint8_t*,size_t){return size_t(0);});auto alert=snap;alert.view.mode=MachineMode::Critical;link.step(t,&alert,sink);assert(wire=="sendme"+end+msg);}
    // Repeatable numerical encoding against legacy casts, without modifying
    // the control data. All values confined to presentation ranges.
    unsigned enc=0;for(int i=0;i<=1200;++i){float pressure=i/100.f;assert(displayTenths(pressure)==int(pressure*10.f));++enc;}
    std::cout<<"Live display: "<<cases<<" partial-write interleavings; "<<enc<<" legacy pressure encoding checks; snapshot, stale-data, page framing, fault and consecutive-shot tests passed\n";
}
