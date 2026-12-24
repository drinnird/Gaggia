#pragma once
#include "../../target/MachineShadow.h"
#include "../../target/FactoryProfiles.h"
#include "../../target/ThermalPreferenceApi.h"
namespace gaggia::target {
// Source-transcribed operational defaults, not electrical or calibration evidence.
// Legacy EEPROM: hpwr=550, mainDivider=5, brewDivider=3, pumpFlowAtZero=.2225,
// brewDelta=true. Legacy steam default 155 is outside current RC10 110..140
// policy, so retain that policy rather than silently increasing its ceiling.
// Legacy boiler fill: start 3000 ms, timeout 8000 ms, settle 1000 ms, skip 85 C.
inline MachineSettings legacyStartupDefaults(){
    MachineSettings c{};
    c.calibration.mainsHz=50; // EEPROM initial value; actual extraction binds detected frequency
    c.calibration.zeroFlowPerClick=.2225f;
    c.thermal={NativeFactoryProfiles[0].program.temperatureC,140.f,11.f,2.f,3.f,550,5,3,true,true,900000000,8.f};
    c.fill.waitUs=3000000;c.fill.timeoutUs=8000000;c.fill.settleUs=1000000;c.fill.skipTemp=85.f;
    return c; // limits and timing acceptance intentionally not inferred from legacy defaults
}
// Existing editor envelope. It is not a physical operating limit.
inline constexpr PhaseLimits FactoryInterfacePhaseLimits{12,12,100,200,180000,85,98};
// Dedicated GCP / PCBv3a / Rev-B factory model, 110 V / 60 Hz.
// The five native profiles use at most 9 bar; the nominal pump polynomial
// cannot cover the diagnostic editor's 12 bar range. This is a recipe
// default, not a physical cutoff. The independent policy must admit it.
// Conservative factory estimation boundary; not the hydraulic cutoff.
inline constexpr float FactoryNominalModelMaxBar=10.f;
inline MachineSettings factoryPlatformDefaults(){
    auto c=legacyStartupDefaults();c.calibration.mainsHz=60;c.requireLocalFill=true;
    c.phaseLimits=FactoryInterfacePhaseLimits;c.phaseLimits.pressure=9.f;
    c.flowPeriod=50000; // Blackpill REFRESH_FLOW_EVERY = 50 ms, not a freshness or lease bound
    return c;
}
inline MachineSettings diagnosticInterfaceDefaults(){
    auto c=legacyStartupDefaults();
    c.calibration={}; // nominal legacy model must not become control authority
    c.policy.minTemperature=0;c.policy.maxTemperature=150;
    c.phaseLimits=FactoryInterfacePhaseLimits; // existing editor envelope only
    return c;
}
// Check that a reviewed configuration can admit the complete immutable catalog
// and all default settings before touching persistent state. Does not qualify hardware.
inline bool reviewedStartupConsistent(const MachineSettings& c){
    if(!c.policy.valid()||!c.calibration.valid()||!c.thermal.valid()||!c.fill.valid()||!c.flowPeriod||c.maxFlowInterval<c.flowPeriod||!c.recoveryUs||c.policy.maxLease>30000||!defaultBrewTemperatureAllowed(c.thermal.brewTemp,c))return false;
    if(c.calibration.minPressure>c.policy.minPressure||c.calibration.maxPressure<c.phaseLimits.pressure||c.phaseLimits.pressure>=c.policy.maxPressure||c.fill.maxPressure>c.policy.maxPressure||c.thermal.maxSteamPressure>=c.policy.maxPressure||c.phaseLimits.temperatureMax>=c.thermal.steamTemp||c.phaseLimits.temperatureMin<=c.policy.minTemperature||c.phaseLimits.temperatureMax>=c.policy.maxTemperature)return false;
    if(uint64_t(c.phaseLimits.timeMs)*1000>c.policy.maxSession||c.fill.timeoutUs>c.policy.maxSession||c.thermal.steamTemp>=c.policy.maxTemperature||c.fill.skipTemp<=c.policy.minTemperature||c.fill.skipTemp>=c.policy.maxTemperature)return false;
    if(!std::isfinite(c.thermal.steamTemp)||c.thermal.steamTemp<110||c.thermal.steamTemp>140||std::floor(c.thermal.steamTemp)!=c.thermal.steamTemp||!thermalPrefsValid({uint32_t(c.thermal.steamTemp),uint32_t(c.thermal.brewDelta),uint32_t(c.thermal.brewOffset*2)},c))return false;
    for(const auto& r:NativeFactoryProfiles)if(!LegacyProgram::validate(r.program,c.phaseLimits))return false;
    return true;
}
}
