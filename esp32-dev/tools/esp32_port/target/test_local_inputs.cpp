#include "LocalInputs.h"
#include <cassert>
#include <iostream>
#include <limits>
using namespace gaggia::target;
int main(){
    LocalInputs a(20,SwitchLayout::BrewSteamWater);
    assert(a.sample(0,true,false,false)==Selection::None);
    assert(a.sample(100,true,false,false)==Selection::None); // boot held
    assert(a.sample(101,false,false,false)==Selection::None);
    assert(a.sample(121,false,false,false)==Selection::None);
    assert(a.sample(122,true,false,false)==Selection::None);
    assert(a.sample(141,true,false,false)==Selection::None);
    assert(a.sample(142,true,false,false)==Selection::Brew);
    assert(a.sample(143,true,false,false)==Selection::Brew);
    assert(a.sample(144,false,false,false)==Selection::None); // immediate release
    assert(a.sample(145,true,false,false)==Selection::None);
    assert(a.sample(200,true,false,false)==Selection::None); // needs stable release
    assert(a.sample(201,false,false,false)==Selection::None);
    assert(a.sample(221,false,false,false)==Selection::None);
    assert(a.sample(222,false,true,false)==Selection::None);
    assert(a.sample(242,false,true,false)==Selection::Steam);
    assert(a.sample(243,true,true,false)==Selection::None); // conflict
    assert(a.sample(244,false,true,false)==Selection::None);
    assert(a.sample(300,false,true,false)==Selection::None);
    assert(a.sample(301,false,false,false)==Selection::None);
    assert(a.sample(321,false,false,false)==Selection::None);
    assert(a.sample(322,false,false,true)==Selection::None);
    assert(a.sample(342,false,false,true)==Selection::HotWater);
    assert(a.sample(343,true,false,false)==Selection::None); // direct change
    assert(a.sample(400,true,false,false)==Selection::None);
    assert(a.sample(399,false,false,false)==Selection::None&&a.clockFault());
    assert(a.sample(500,false,false,false)==Selection::None&&a.clockFault());
    LocalInputs two(20);
    assert(two.sample(0,true,true,false)==Selection::None);
    assert(two.sample(100,true,true,false)==Selection::None);
    assert(two.sample(101,false,false,false)==Selection::None);
    assert(two.sample(121,false,false,false)==Selection::None);
    assert(two.sample(122,false,true,false)==Selection::None);
    assert(two.sample(142,false,true,false)==Selection::Steam);
    assert(two.sample(143,true,true,false)==Selection::None);
    assert(two.sample(163,true,true,false)==Selection::HotWater);
    assert(two.sample(164,false,true,false)==Selection::None);
    assert(two.sample(184,false,true,false)==Selection::Steam);
    assert(two.sample(185,false,false,false)==Selection::None);
    LocalInputs bad(0);assert(bad.sample(1,false,false,false)==Selection::None&&bad.clockFault());
    SampleReceiver rx;
    assert(rx.consume(100,{1,{9,90,true}}).valid);
    auto retained=rx.consume(105,{1,{9,90,true}});assert(retained.time==90);
    assert(!rx.consume(110,{2,{0,0,false}}).valid); // invalidate immediately
    assert(!rx.consume(111,{2,{0,0,false}}).valid);
    assert(rx.consume(120,{3,{5,115,true}}).valid);
    assert(!rx.consume(130,{4,{std::numeric_limits<float>::infinity(),125,true}}).valid);
    assert(!rx.consume(140,{3,{5,115,true}}).valid&&rx.fault());
    assert(!rx.consume(150,{5,{6,149,true}}).valid);
    SampleReceiver future;assert(!future.consume(100,{1,{9,101,true}}).valid&&future.fault());
    SampleReceiver old;assert(old.consume(100,{1,{9,90,true}}).valid);assert(!old.consume(101,{2,{9,89,true}}).valid&&old.fault());
    SampleReceiver clock;assert(clock.consume(100,{1,{9,90,true}}).valid);assert(!clock.consume(99,{1,{9,90,true}}).valid&&clock.fault());
    SampleReceiver missing;assert(!missing.consume(0,{}).valid&&missing.fault());
    std::cout<<"PASS: switch release/press debounce, conflict, boot-held, clock failure and sample publication validity cases\n";
}
