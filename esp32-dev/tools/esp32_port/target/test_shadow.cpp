#include "ShadowPump.h"
#include <cassert>
#include <iostream>
using namespace gaggia::target;
using namespace gaggia::simulation;
struct Fixture {
    ShadowPump p;
    LineTiming t{};
    uint64_t now=1000, armedAt=0;
    unsigned calls=0;
    bool armOk=true;
    explicit Fixture(unsigned rate){assert(timingFor(rate,t));assert(p.reset(now));for(unsigned i=0;i<33;++i){now+=t.nominalUs;edge();}assert(p.stats().rate==rate);}
    void edge(){p.edge(now,[&](uint64_t us){assert(us==t.gateUs);++calls;armedAt=now;return armOk;});}
    void next(){now+=t.nominalUs;edge();}
    void ack(unsigned delay=0){p.expired(armedAt+t.gateUs+delay);}
};
int main(){
    unsigned long comparisons=0;
    for(unsigned rate:{50u,60u,100u,120u})for(unsigned power=0;power<=100;++power){
        Fixture f(rate);PumpTimingModel ref;assert(ref.configure(rate,f.now));
        for(unsigned i=0;i<300;++i){
            // Renew immediately before the edge; expiry is explicitly acknowledged.
            const auto renewal=f.now+f.t.nominalUs-100;
            if(power){assert(f.p.command(renewal,power,30000));assert(ref.authorize(renewal,30000));assert(ref.command(renewal,power));}
            else {assert(f.p.command(renewal,0,0));ref.stop(renewal);}
            f.next();auto expected=ref.edge(f.now);
            auto s=f.p.stats();assert(s.pending==expected.gate);assert(s.activations==ref.totalCount());assert(s.fault==ShadowFault::None);
            if(expected.gate){f.ack();ref.timerExpired(f.now+f.t.gateUs,expected.generation);assert(!f.p.stats().pending);}
            ++comparisons;
        }
        assert(f.p.takeCount()==ref.takeCount());assert(f.p.takeCount()==0);assert(f.p.stats().arms==f.p.stats().callbacks);
    }
    for(unsigned rate:{50u,60u,100u,120u}){
        {Fixture f(rate);assert(f.p.command(f.now,100,30000));f.next();assert(f.p.stats().pending);f.p.edge(f.now+100,[&](auto){assert(false);return false;});assert(f.calls==1);f.ack(100);assert(f.p.stats().maxLateUs==100);}
        {Fixture f(rate);assert(f.p.command(f.now,100,30000));f.next();assert(f.p.stats().pending);assert(f.p.command(f.now+10,0,0));assert(!f.p.stats().logicalGate);assert(!f.p.reset(f.now+11));f.ack();assert(f.p.stats().fault==ShadowFault::None);}
        {Fixture f(rate);assert(f.p.command(f.now,100,30000));f.armOk=false;f.next();assert(f.p.stats().fault==ShadowFault::AlarmArm);assert(f.p.stats().activations==0);}
        {Fixture f(rate);assert(f.p.command(f.now,100,30000));f.next();f.p.poll(f.now+f.t.gateUs+251);assert(f.p.stats().fault==ShadowFault::AlarmLate);assert(!f.p.stats().logicalGate);assert(!f.p.command(f.now+f.t.gateUs+252,100,30000));}
        {Fixture f(rate);assert(f.p.command(f.now,100,30000));f.next();f.p.expired(f.now+f.t.gateUs-1);assert(f.p.stats().fault==ShadowFault::UnexpectedAlarm);}
        {Fixture f(rate);f.p.expired(f.now+1);assert(f.p.stats().fault==ShadowFault::UnexpectedAlarm);}
        {Fixture f(rate);f.p.poll(f.now+f.t.nominalUs*2);assert(f.p.stats().fault==ShadowFault::Model);assert(!f.p.command(f.now+f.t.nominalUs*2,100,30000));}
        {Fixture f(rate);f.p.poll(f.now-1);assert(f.p.stats().fault==ShadowFault::Clock);}
    }
    std::cout<<"PASS: "<<comparisons<<" shadow pump decision comparisons and 32 explicit fault/acknowledgement cases and 4 nonfault lease-boundary skips\n";
}
