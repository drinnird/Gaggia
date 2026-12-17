#include "StationOwner.h"
#include "LocalDiscovery.h"
#include <cassert>
#include <iostream>
using namespace gaggia::target;
struct Radio {
    bool enabled=true,attemptOk=true;StationLink current{};unsigned attempts=0,cancels=0,stops=0;
    bool prepared()const{return enabled;}
    bool beginAttempt(){++attempts;current={0,current.epoch+1};return attemptOk;}
    void cancelAttempt(){++cancels;current={0,current.epoch+1};}
    StationLink link()const{return current;}
    void shutdown(){++stops;enabled=false;current={0,current.epoch+1};}
};
struct Service {
    bool startOk=true,stepOk=true,active=false;unsigned starts=0,steps=0,stops=0,revocations=0;
    bool start(uint64_t){assert(!active);++starts;return active=startOk;}
    bool step(uint64_t){assert(active);++steps;return stepOk;}
    void stop(){if(active)++revocations;active=false;++stops;}
};
struct Discovery {
    bool ok=true,active=false;unsigned starts=0,stops=0;
    bool start(){assert(!active);++starts;return active=ok;}
    void stop(){active=false;++stops;}
};
int main(){
    Radio r;Service s;StationOwner<Radio,Service> o(r,s,{100,10,40,25});
    assert(o.start(0)&&o.state()==StationState::Connecting&&r.attempts==1);
    assert(!o.start(1));assert(o.step(99,true,true)&&!s.starts);
    assert(o.step(100,true,true)&&o.state()==StationState::Backoff&&r.cancels==1);
    assert(o.step(109,true,true)&&r.attempts==1);assert(o.step(110,true,true)&&r.attempts==2);
    r.current.ipv4=42;assert(o.step(111,true,false)&&o.state()==StationState::Online&&!s.starts);
    assert(o.step(112,true,false)&&!s.starts); // owner credentials not yet provisioned
    assert(o.step(113,true,true)&&s.active&&o.serving());
    assert(o.step(114,true,true)&&s.steps==1);
    // Same-IP re-association between polls cannot preserve a session.
    ++r.current.epoch;assert(o.step(115,true,true)&&!s.active&&s.revocations==1);
    assert(o.step(116,true,true)&&s.starts==2&&s.active);
    r.current.ipv4=43;assert(o.step(117,true,true)&&!s.active&&s.revocations==2);
    assert(o.step(118,true,true)&&s.active);
    s.stepOk=false;assert(o.step(119,true,true)&&!s.active&&r.attempts==2);
    assert(o.step(143,true,true)&&s.starts==3);s.stepOk=true;s.startOk=false;
    assert(o.step(144,true,true)&&s.starts==4&&!s.active);
    assert(o.step(168,true,true)&&s.starts==4);s.startOk=true;
    assert(o.step(169,true,true)&&s.active&&s.starts==5);
    assert(o.step(170,true,false)&&!s.active&&o.state()==StationState::Online);
    assert(o.step(171,true,true)&&s.active);
    r.current.ipv4=0;++r.current.epoch;
    assert(o.step(172,true,true)&&!s.active&&o.state()==StationState::Backoff);
    assert(o.step(182,true,true)&&r.attempts==3);
    assert(o.step(183,false,true)==false&&o.state()==StationState::Disabled&&!r.enabled&&!s.active);
    assert(!o.start(184));r.enabled=true;assert(o.start(184));
    assert(!o.step(183,true,true)&&o.state()==StationState::Fault&&!r.enabled);
    o.stop();assert(o.state()==StationState::Disabled);
    auto stats=o.stats();assert(stats.attempts==4&&stats.connectTimeouts==1&&stats.linkChanges==3&&stats.serviceFailures==2);
    // Repeated immediate failures must use capped backoff; no tight retry loop.
    Radio bad;bad.attemptOk=false;Service quiet;StationOwner<Radio,Service> retry(bad,quiet,{100,10,40,25});
    assert(retry.start(0));uint64_t now=0;unsigned expected=1;
    for(unsigned i=0;i<1000;++i){const uint64_t delay=i==0?10:i==1?20:40;
        assert(retry.step(now+delay-1,true,true)&&bad.attempts==expected);
        now+=delay;++expected;assert(retry.step(now,true,true)&&bad.attempts==expected);}
    assert(!quiet.starts&&!quiet.steps);retry.stop();
    // Repeated online reconnects, alternating same and changed IPs, no stale session.
    Radio rr;Service ss;StationOwner<Radio,Service> cycle(rr,ss,{100,10,40,25});assert(cycle.start(0));
    rr.current.ipv4=1;assert(cycle.step(1,true,true));assert(cycle.step(2,true,true)&&ss.active);
    for(unsigned i=0;i<1000;++i){++rr.current.epoch;if(i%2)++rr.current.ipv4;
        assert(cycle.step(3+2*i,true,true)&&!ss.active);
        assert(cycle.step(4+2*i,true,true)&&ss.active);}
    assert(ss.revocations==1000&&ss.starts==1001&&rr.attempts==1);cycle.stop();assert(!ss.active);
    Radio invalid;Service none;StationOwner<Radio,Service> badPolicy(invalid,none,{0,10,40,25});assert(!badPolicy.start(0));
    // Optional local discovery never advertises an absent listener, nor stops
    // an otherwise healthy service solely because discovery is unavailable.
    Service server;Discovery discovery;LocalDiscoveryService<Service,Discovery> local(server,discovery);
    server.startOk=false;assert(!local.start(1)&&!discovery.starts);local.stop();
    server.startOk=true;discovery.ok=false;assert(local.start(2)&&server.active&&!local.advertised());
    assert(local.discoveryFailures()==1&&local.step(3));local.stop();assert(!server.active&&!discovery.active);
    discovery.ok=true;assert(local.start(4)&&local.advertised());assert(!local.start(5));local.stop();
    assert(!local.advertised()&&!discovery.active&&!server.active);
    std::cout<<"Station owner: 1000 capped retry sequences, 1000 link-identity changes, DHCP wait, same-IP reconnect, address change, service retry, permission withdrawal, clock regression and independent radio/service shutdown and optional discovery passed.\n";
}
