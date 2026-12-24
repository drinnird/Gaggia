#pragma once
// PCBv3a / Rev-B physical output implementation, not a qualified release.
// Legacy PCB valve and boiler are active high. Pump PSM uses the existing
// zero-cross/one-shot timing engine. The locally commissioned startup can install this adapter. Existing machine
// protections, reset/electrical and timing/cache-off review remain prerequisites.
// No additional inhibit-feedback hardware is required for the native path.
#include <driver/gpio.h>
#include <soc/gpio_struct.h>
#include <esp_attr.h>
#include "../../target/ShadowPump.h"
#include "../../control/ControlPrimitives.h"
#include "../../../../hardware/ESP32-Adapter/Rev-B/pins_rev_b.h"
namespace gaggia::target {
// Evidence supplied only by a future trusted local commissioning owner, never
// by UI, HTTP, NVS, profile data or synthetic runtime settings. These fields
// record prerequisites; they are NOT themselves a hardware interlock.
struct Pcbv3aOutputApproval {
    bool externalInhibitVerified=false;
    bool resetAndElectricalVerified=false;
    bool timerAndCacheOffVerified=false;
    bool independentThermalPressureVerified=false;
    bool controllerCalibrationVerified=false;
    // Rev-B has no independent inhibit feedback. The existing machine
    // protections and reset/cache-off review must still be independently verified.
    bool nativeProtectionReviewed=false;
    bool allowed()const{return (externalInhibitVerified||nativeProtectionReviewed)&&resetAndElectricalVerified&&timerAndCacheOffVerified&&independentThermalPressureVerified&&controllerCalibrationVerified;}
};
// All stateful methods are serialized with the existing pump
// ISR/task mux. Never energize from an API/HMI handler or the service task.
class Pcbv3aActuatorPort {
    static_assert(rev_b::ACTUATOR_ACTIVE_HIGH,"PCBv3a requires active-high output mapping");
    static_assert(rev_b::PIN_PUMP<32&&rev_b::PIN_HEATER<32&&rev_b::PIN_VALVE<32,"Review GPIO register bank");
    static constexpr uint32_t Pump=1u<<rev_b::PIN_PUMP,Heat=1u<<rev_b::PIN_HEATER,Valve=1u<<rev_b::PIN_VALVE,All=Pump|Heat|Valve;
public:
    // Before the output lease timer is released; use the reviewed PCBv3a
    // native protection path or the historical externally inhibited fixture. Preload low before enabling output pads.
    static bool configurePins(const Pcbv3aOutputApproval& approval){
        if(!approval.allowed())return false;
        return forceSafePins();
    }
    static bool forceSafePins(){
        GPIO.out_w1tc=All;
        gpio_config_t c{};c.pin_bit_mask=All;c.mode=GPIO_MODE_OUTPUT;
        c.pull_up_en=GPIO_PULLUP_DISABLE;c.pull_down_en=GPIO_PULLDOWN_DISABLE;c.intr_type=GPIO_INTR_DISABLE;
        if(gpio_config(&c)!=ESP_OK){GPIO.out_w1tc=All;return false;}
        GPIO.out_w1tc=All;return (GPIO.out&All)==0;
    }
    void markConfigured(){configured_=true;off();}
    // Called only after the separate SDK timer has started successfully.
    void enableLeaseClock(){if(configured_&&!fault_)enabled_=true;}
    bool enabled()const{return enabled_;}
    bool healthy()const{return !fault_;}
    // GPIO output latch only, not independent electrical feedback. Called
    // under the controller mux before allowing a flash transaction.
    bool storageOff()const{return enabled_&&!fault_&&!active_&&!expires_&&!authorizedPump_&&(GPIO.out&All)==0;}
    // No grant => de-energize. A failed commit or deadline is latched; only a
    // fresh commissioning boot may clear it. No automatic restart after fault.
    GAGGIA_TIMING_INLINE void off(){if(configured_)GPIO.out_w1tc=All;active_=0;expires_=0;authorizedPump_=false;}
    GAGGIA_TIMING_INLINE void trip(){off();fault_=true;}
    // Must be invoked by a timer independent of controller/service scheduling.
    // Callback latency and actual pad timing still require physical evidence.
    GAGGIA_TIMING_INLINE bool supervise(uint64_t now){
        if(!enabled_)return true;
        if(fault_)return false;
        if(expires_&&now>=expires_){trip();return false;}
        return true;
    }
    // Apply the controller's ORIGINAL absolute expiry; never extend it here.
    bool commit(uint64_t now,const control::Grant& g,const ShadowStats& st){
        if(!enabled_)return !fault_;
        if(!supervise(now)||st.fault!=ShadowFault::None){trip();return false;}
        if(!g.allowed){off();return true;}
        const auto d=g.demand;
        if(now<g.issued||now>=g.expires||g.expires-g.issued>30000||!st.rate||
           !std::isfinite(d.pump)||d.pump<0||d.pump>100){trip();return false;}
        const uint32_t next=(d.heat?Heat:0u)|(d.valve?Valve:0u);
        authorizedPump_=d.pump>0;
        expires_=(next||authorizedPump_)?g.expires:0;
        // Pump is never asserted here; only an admitted zero-cross pulse may
        // assert it. Revoke it immediately if the demand or gate is gone.
        if(!authorizedPump_||!st.logicalGate){GPIO.out_w1tc=Pump;active_&=~Pump;}
        GPIO.out_w1tc=(Heat|Valve)&~next;
        GPIO.out_w1ts=next;
        active_=(active_&Pump)|next;
        return true;
    }
    GAGGIA_TIMING_INLINE bool edge(uint64_t now,const ShadowStats& before,const ShadowStats& after){
        if(!enabled_)return true;
        if(!supervise(now)||after.fault!=ShadowFault::None){trip();return false;}
        if(!after.logicalGate){GPIO.out_w1tc=Pump;active_&=~Pump;return true;}
        // Noise/repeated IRQ cannot start another pulse. Only the newly
        // accepted PSM decision with its already-armed one-shot can do so.
        if(after.arms==before.arms)return true;
        if(!authorizedPump_||!expires_||!after.pending){trip();return false;}
        GPIO.out_w1ts=Pump;active_|=Pump;return true;
    }
    GAGGIA_TIMING_INLINE void pulseEnded(){if(configured_)GPIO.out_w1tc=Pump;active_&=~Pump;}
private:
    bool configured_=false,enabled_=false,fault_=false,authorizedPump_=false;
    uint32_t active_=0;uint64_t expires_=0;
};
// Explicit installation path, never invoked by any current setup() or
// synthetic fixture. Must run on the existing controller owner core.
bool installPcbv3aActuatorPort(const Pcbv3aOutputApproval&);
}
