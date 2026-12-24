// Compile-only planning candidates; no sensor/peripheral initialization or outputs.
#include <Arduino.h>
#include <esp_timer.h>
#include "../../target/ThermalPlan.h"
extern "C" __attribute__((noinline)) unsigned gaggia_thermal_link_check(){
    using namespace gaggia::target;
    const uint64_t now=static_cast<uint64_t>(esp_timer_get_time());
    ThermalPlan thermal({93,140,11,2,3,100,2,4,true,true,900000000});
    const auto h=thermal.step(now,static_cast<ThermalMode>(now%4),93,3,2);
    const gaggia::control::Policy policy{1,150,-.2f,12,100000,30000,15000,15000,60000000};
    StartupFill fill({3000000,8000000,1000000,85,4},policy);
    fill.tick(now,{30,now,true},{0,now,true},true,true,true);
    const auto f=fill.tick(now+3000000,{30,now+3000000,true},{0,now+3000000,true},true,true,true);
    return unsigned(h.valid)+unsigned(h.heat)+h.pump+f.pump;
}
