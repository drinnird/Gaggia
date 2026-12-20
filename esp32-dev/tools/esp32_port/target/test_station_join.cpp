#include "../isolated_web/src/StationJoin.h"
#include <cassert>
#include <iostream>
using namespace gaggia::webbench;
int main(){
    StationJoin j;StationEvidence good{true,true,true,true,6,true};
    assert(j.poll(0,good)==JoinResult::Idle);
    assert(j.begin(100));assert(!j.begin(101));
    assert(j.poll(99,good)==JoinResult::TimedOut);assert(!j.active());
    assert(j.begin(100));assert(j.poll(100+StationJoin::TimeoutUs,good)==JoinResult::TimedOut);
    assert(j.begin(100));assert(j.poll(99+StationJoin::TimeoutUs,good)==JoinResult::Connected);
    assert(j.poll(100,good)==JoinResult::Idle);
    assert(!j.begin(UINT64_MAX-StationJoin::TimeoutUs+1));
    assert(j.begin(UINT64_MAX-StationJoin::TimeoutUs));assert(j.poll(UINT64_MAX,good)==JoinResult::TimedOut);
    assert(j.begin(0));j.cancel();assert(j.poll(1,good)==JoinResult::Idle);
    unsigned count=0;
    for(unsigned ch=0;ch<=255;++ch)for(unsigned bits=0;bits<32;++bits){
        StationEvidence e{bool(bits&1),bool(bits&2),bool(bits&4),bool(bits&8),ch,bool(bits&16)};
        assert(j.begin(100));auto r=j.poll(101,e);
        if(!e.associated||!e.infoAvailable)assert(r==JoinResult::Pending);
        else if(!e.exactSsid||!e.supportedAuth||ch<1||ch>14)assert(r==JoinResult::Rejected);
        else assert(r==(e.hasAddress?JoinResult::Connected:JoinResult::Pending));
        if(r==JoinResult::Pending){assert(j.active());assert(j.poll(100+StationJoin::TimeoutUs,e)==JoinResult::TimedOut);}
        assert(!j.active());++count;
    }
    assert(j.begin(0));auto waiting=good;waiting.hasAddress=false;
    for(uint64_t t=0;t<StationJoin::TimeoutUs;t+=100000)assert(j.poll(t,waiting)==JoinResult::Pending);
    assert(j.poll(StationJoin::TimeoutUs-1,good)==JoinResult::Connected);
    std::cout<<"Station join: "<<count<<" evidence combinations, DHCP delay, deadline, duplicate begin, cancellation, clock rollback and overflow passed (host policy only).\n";
}
