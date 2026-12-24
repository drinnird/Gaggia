#include "LiveDeliveryCapture.h"
#include <cassert>
#include <iostream>
using namespace gaggia::target;
int main(){
    LiveDeliveryCapture c;LiveTelemetry l{};uint64_t now=1000000;
    l.committed=true;l.shotId=1;l.shotRunning=true;l.view.mode=MachineMode::Brew;l.pressureAge=30000;
    auto sample=[&](uint64_t t,uint64_t clicks){l.captured=t;l.deliveryCount={t,clicks,true,100};l.pressure={3,t-1000,true};now=t;};
    assert(!c.hasWorkspace());sample(now,10);assert(c.begin(now,l)&&c.token()==1&&c.size()==0&&c.hasWorkspace());
    sample(now+50000,12);c.observe(now,l);assert(c.size()==1&&c.window(0)->count.total==12);
    c.observe(now,l);assert(c.size()==1);sample(now+50000,14);assert(c.finish(now,l)&&c.state()==LiveDeliveryCapture::State::Complete&&c.size()==2&&c.latest().total==14);
    assert(c.begin(now,l));sample(now+100001,15);c.observe(now,l);assert(c.state()==LiveDeliveryCapture::State::Interrupted&&!c.hasWorkspace());
    assert(c.begin(now,l));sample(now+50000,16);l.shotId=2;c.observe(now,l);assert(c.state()==LiveDeliveryCapture::State::Interrupted&&!c.hasWorkspace());
    assert(c.begin(now,l));sample(now+50000,17);l.deliveryCount.edgeRate=120;c.observe(now,l);assert(c.state()==LiveDeliveryCapture::State::Interrupted&&!c.hasWorkspace());
    sample(now+50000,17);assert(c.begin(now,l));sample(now+50000,18);l.pressure.valid=false;c.observe(now,l);assert(c.state()==LiveDeliveryCapture::State::Interrupted&&!c.hasWorkspace());
    sample(now+50000,18);assert(c.begin(now,l));l.shotRunning=false;c.observe(now,l);assert(c.state()==LiveDeliveryCapture::State::Interrupted&&!c.begin(now,l));
    l.shotRunning=true;sample(now+50000,18);assert(c.begin(now,l));for(size_t i=0;i<LiveDeliveryCapture::Capacity;++i){sample(now+50000,19+i);c.observe(now,l);}assert(c.size()==LiveDeliveryCapture::Capacity);sample(now+50000,19+LiveDeliveryCapture::Capacity);c.observe(now,l);assert(c.state()==LiveDeliveryCapture::State::Interrupted&&!c.hasWorkspace());
    sample(now+50000,1000);assert(c.begin(now,l));sample(now+50000,1002);assert(c.finish(now,l));auto token=c.token();c.cancel();assert(!c.hasWorkspace()&&c.token()==token&&c.window(0)==nullptr);
    std::cout<<"PASS: live delivery capture timestamp markers, exact count/pressure samples, duplicate suppression, gap, changed shot/rate, invalid sensor, switch release and buffer limit rejection. Synthetic telemetry only.\n";
}
