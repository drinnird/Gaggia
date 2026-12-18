#include "DisplayOutput.h"
#include "RuntimeSchedule.h"
#include <cassert>
#include <iostream>
#include <string>
using namespace gaggia::target;
// Historical standalone popup writer reference, not runtime code.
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

static std::string text(const PopupFrame& f){return std::string(reinterpret_cast<const char*>(f.bytes.data()),f.size);}
int main(){
    unsigned boundaries=0;
    // Exact legacy eligibility, countdown window, normal completion and reset.
    for(float p:{.69f,.7f,.71f,3.f})for(float t:{99.f,99.99f,100.f,101.f}){
        IdleRelief r;r.reset(0);bool expected=p>=.7f&&t<100;
        assert(r.step(26499999,true,p,t).countdown==-1);
        assert(r.step(26500000,true,p,t).countdown==(expected?3:-1));
        assert(r.step(29500000,true,p,t).countdown==(expected?0:-1));
        assert(r.step(29500001,true,p,t).countdown==-1);
        assert(r.step(30000000,true,p,t).active==expected);
        assert(r.step(30001000,true,p,t).active==expected);
        assert(!r.step(30002000,true,.69f,t).active);
        assert(!r.step(30003000,true,2,90).active);++boundaries;
    }
    IdleRelief r;r.reset(0);assert(r.step(30000000,true,1,90).active);assert(!r.step(30001000,false,1,90).active);assert(!r.step(30002000,true,1,90).active);
    MachineView v{};v.relief.active=true;auto f=popupFrame(v);
    const std::string suffix="\xff\xff\xff";
    assert(text(f)=="popupMSG.t0.txt=\"Relieving Pressure...\""+suffix+"page popupMSG"+suffix);
    v.relief={false,3};assert(text(popupFrame(v)).find("Relieving pressure in: 3")!=std::string::npos);
    v.notice=ReleaseNotice::Both;assert(text(popupFrame(v)).find("Turn both switches OFF")!=std::string::npos);
    v.mode=MachineMode::Critical;assert(text(popupFrame(v)).find("Controller fault")!=std::string::npos);
    v={};assert(!popupFrame(v).size);
    // Every possible short-write boundary including a completely blocked FIFO.
    for(size_t chunk=1;chunk<=f.size;++chunk){
        PopupOutput output;std::string received;v={};v.relief.active=true;
        auto blocked=[](const uint8_t*,size_t){return size_t(0);};output.step(1,v,blocked);
        auto sink=[&](const uint8_t* p,size_t n){n=std::min(n,chunk);received.append(reinterpret_cast<const char*>(p),n);return n;};
        for(size_t i=0;i<f.size+2;++i)output.step(2+i,v,sink);
        assert(received==text(f));
        v={};output.step(2000000,v,sink);assert(received==text(f));
    }
    {PopupOutput output;v={};v.relief.active=true;output.step(1,v,[](const uint8_t*,size_t){return size_t(0);});v={};output.step(2,v,[](const uint8_t*,size_t){assert(false);return size_t(0);});}
    RuntimeSchedule schedule;unsigned commits=0,feeds=0,failures=0;bool accept=true;
    auto commit=[&](){++commits;return accept;};auto failed=[&](){++failures;};auto feed=[&](){++feeds;};
    assert(schedule.begin(0,5000));assert(schedule.poll(4999,commit,failed,feed)&&commits==0);
    assert(schedule.poll(5000,commit,failed,feed)&&commits==1&&feeds==1);
    assert(schedule.poll(22000,commit,failed,feed)&&commits==2&&feeds==2&&schedule.stats().missed==2&&schedule.stats().maxLateness==12000);
    accept=false;assert(!schedule.poll(25000,commit,failed,feed)&&failures==1&&feeds==2&&schedule.stats().rejections==1);
    assert(!schedule.poll(24000,commit,failed,feed)&&failures==2&&feeds==2);
    std::cout<<"WP14 relief boundary scenarios: "<<boundaries<<"; UART short-write boundaries: "<<f.size<<"; runtime deadline and failed commit tests passed\n";
}
