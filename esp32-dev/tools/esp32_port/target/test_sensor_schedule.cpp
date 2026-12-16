#include "SensorSchedule.h"
#include <cassert>
#include <iostream>
using namespace gaggia::target;
int main(){SensorSchedule s;unsigned reads=0,publishes=0;SamplePublication last;
    auto read=[&](){++reads;return gaggia::control::Sample{5,100,true};};
    auto pub=[&](SamplePublication p){last=p;++publishes;return true;};
    assert(s.start(0,100));assert(!s.start(0,100));assert(s.poll(99,read,pub)&&!reads&&!publishes);
    assert(s.poll(100,read,pub)&&reads==1&&last.sequence==1&&last.sample.valid);
    assert(s.poll(350,read,pub)&&reads==1&&last.sequence==2&&!last.sample.valid);
    assert(s.poll(399,read,pub)&&publishes==2);assert(s.poll(400,read,pub)&&reads==2&&last.sequence==3);
    assert(!s.poll(399,read,pub)&&s.fault());assert(!s.poll(500,read,pub));
    SensorSchedule t;assert(t.start(0,100));assert(!t.poll(100,read,[](SamplePublication){return false;}));assert(t.fault());
    std::cout<<"PASS: worker deadline schedule, no catch-up, invalid publication on skipped slot, sequence and terminal queue failure\n";
}
