// Compile/link-only. Synthetic policy and samples. No actuator sink or task started.
#include <Arduino.h>
#include <esp_timer.h>
#include "../../target/SessionCoordinator.h"
#include "../../target/SensorSchedule.h"
extern "C" __attribute__((noinline)) unsigned gaggia_session_link_check(){
    using namespace gaggia::target;
    const auto now=static_cast<uint64_t>(esp_timer_get_time());
    const gaggia::control::Policy fixture{1,150,-1,12,150000,25000,15000,10000,500000};
    ShadowPump pump; pump.reset(now);
    SessionCoordinator session(fixture);
    SensorSchedule schedule; schedule.start(now,10000);
    SamplePublication pub{};
    schedule.poll(now+10000,[&](){return gaggia::control::Sample{5,now,false};},[&](SamplePublication p){pub=p;return true;});
    SessionInput input{};input.pressure=pub.sample;
    session.tick(now+10000,input,{},pump,now+10000);
    return static_cast<unsigned>(session.state())+static_cast<unsigned>(pub.sequence);
}
