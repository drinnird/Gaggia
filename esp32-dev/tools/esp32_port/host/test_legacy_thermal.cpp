#include "functional/just_do_coffee.h"
#include "../target/ThermalPlan.h"
#include <cassert>
#include <iostream>
using namespace gaggia::target;
unsigned long steamTime=0;
static bool heat=false,valve=false;static unsigned pump=0;
void digitalWrite(int pin,int level){if(pin==relayPin)heat=level==HIGH;if(pin==valvePin)valve=level==HIGH;}
void setPumpToRawValue(uint8_t n){pump=n;}
void setPumpOff(){pump=0;}
void lcdTargetState(int){}
int main(){
    const ThermalSettings cfg{93,140,11,2,3,100,2,4,true,true,900000000};
    eepromValues_t legacy{};legacy.activeProfile=0;legacy.steamSetPoint=140;legacy.offsetTemp=7;legacy.hpwr=100;legacy.mainDivider=2;legacy.brewDivider=4;legacy.profiles[0].setpoint=93;
    unsigned steamCases=0,waterCases=0,steadyCases=0;
    for(int ti=0;ti<=640;++ti){const float t=ti*.25f;SensorState state{};state.temperature=t;state.steamSwitchState=true;
        valve=true;pump=0;heat=false;hotWaterMode(state);auto w=hotWaterPlan(t);assert(w.valid&&w.pump==pump&&w.heat==heat&&!valve);++waterCases;
        for(int pi=0;pi<=48;++pi){state.smoothedPressure=pi*.25f;heat=false;pump=0;steamTime=0;steamCtrl(legacy,state);ThermalPlan plan(cfg);auto s=plan.step(0,ThermalMode::Steam,t,state.smoothedPressure,0);assert(s.valid&&s.heat==heat&&s.pump==pump);++steamCases;}
        // Only steady regions; the legacy pulse function has persistent static
        // state and the mock clock is fixed, so pulse trace parity is separate.
        if(t<=83||t>=93){heat=false;justDoCoffee(legacy,state,false);ThermalPlan p(cfg);assert(p.step(0,ThermalMode::Idle,t,0,0).heat==heat);++steadyCases;}
        if(t<=88||t>93){heat=false;state.pumpFlow=0;legacy.brewDeltaState=false;justDoCoffee(legacy,state,true);ThermalSettings c=cfg;c.brewDelta=false;ThermalPlan p(c);assert(p.step(0,ThermalMode::Brew,t,0,0).heat==heat);++steadyCases;}
    }
    std::cout<<"PASS: "<<steamCases<<" legacy steam demand comparisons, "<<waterCases<<" hot-water demand comparisons, "<<steadyCases<<" steady idle/brew heat comparisons against compiled original thermal source (no pulse trace parity)\n";
}
