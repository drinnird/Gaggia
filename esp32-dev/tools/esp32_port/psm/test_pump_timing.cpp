#include <cassert>
#include <iostream>
#include "PumpTimingModel.h"
using namespace gaggia::simulation;

int main() {
    uint64_t comparisons=0;
    for(unsigned rate:{50u,60u,100u,120u}) {
        LineTiming t{}; assert(timingFor(rate,t));
        FrequencyQualifier q;
        assert(q.edge(0)==0);
        for(unsigned i=1;i<32;i++) assert(q.edge(i*t.nominalUs)==0);
        assert(q.edge(32*t.nominalUs)==rate);
        for(unsigned demand=0;demand<=100;demand++) {
            PumpTimingModel m; assert(m.configure(rate,0));
            gaggia::PsmCore reference; assert(reference.configure(t.divider)); reference.setDemand(demand);
            unsigned expectedCount=0;
            for(unsigned i=1;i<=400;i++) {
                const auto now=i*t.nominalUs;
                assert(m.authorize(now,30000)); assert(m.command(now,demand));
                auto e=m.edge(now); auto d=reference.acceptedEdge();
                assert(e.accepted && e.gate==d.enabled && e.counted==d.counted);
                expectedCount+=d.counted; ++comparisons;
                if(e.gate) {
                    m.advance(now+t.gateUs-1); assert(m.gate());
                    m.advance(now+t.gateUs); assert(!m.gate());
                }
                if(i%10==0) { assert(m.takeCount()==expectedCount); expectedCount=0; }
            }
            assert(m.takeCount()==0); assert(m.fault()==Fault::None);
        }
    }
    FrequencyQualifier q; unsigned qualified=0;
    for(unsigned i=0;i<100;i++) { qualified=q.edge(i*13000); }
    assert(!qualified);
    PumpTimingModel m; assert(!m.configure(77,0)); assert(!m.authorize(0,30000));
    assert(m.configure(120,0)); assert(m.authorize(0,30000)); assert(m.command(0,100));
    assert(!m.edge(1000).accepted); auto e=m.edge(8333); assert(e.gate && e.counted);
    m.stop(8400); assert(!m.gate()&&!m.armed()); assert(!m.edge(16666).gate);
    assert(m.authorize(16666,30000)); assert(m.command(16666,100)); auto newer=m.edge(24999); assert(newer.gate);
    m.timerExpired(25000,e.generation); assert(m.gate()); // stale alarm cannot cancel new pulse
    m.advance(29999); assert(!m.gate());
    m.advance(36000); assert(m.fault()==Fault::LineLost&&!m.armed());
    assert(!m.authorize(36000,30000)); assert(!m.edge(40000).gate);
    assert(m.configure(100,0)); assert(m.authorize(0,30000)); assert(m.command(0,100));
    assert(!m.edge(10000,false).gate); assert(m.fault()==Fault::TimerArmFailed && m.totalCount()==0);
    assert(m.configure(100,0)); assert(m.authorize(0,14000)); assert(m.command(0,100));
    assert(!m.edge(10000).gate && m.fault()==Fault::None); // insufficient remaining lease, skip pulse
    assert(m.totalCount()==0);assert(m.authorize(12000,30000));assert(m.command(12000,100));
    assert(!m.edge(20000).gate); // do not replay the suppressed divided half
    assert(m.edge(30000).gate&&m.totalCount()==1);
    assert(m.configure(100,0)); assert(m.authorize(0,30000)); assert(m.command(0,100));
    assert(m.edge(10000).gate); assert(m.takeCount()==1); assert(m.totalCount()==1);
    assert(m.edge(20000).gate); assert(m.takeCount()==0); // divided held decision
    m.advance(30000); assert(!m.gate() && m.fault()==Fault::LeaseExpired);
    assert(m.configure(50,0)); assert(m.authorize(0,30000)); assert(m.command(0,100));
    m.advance(100); m.advance(99); assert(m.fault()==Fault::ClockRegression);
    std::cout<<comparisons<<" timed decisions; frequency windows, pulse expiry, early noise, OFF, stale timer, loss of line, lease, arm failure, counts passed\n";
}
