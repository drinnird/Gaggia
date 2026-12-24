#include "../sdk_probe/src/legacy_startup_defaults.h"
#include "TemporaryProfileApi.h"
#include <cassert>
#include <iostream>
using namespace gaggia::target;
int main(){
    auto c=legacyStartupDefaults();
    assert(c.thermal.pulseMs==550&&c.thermal.mainDivider==5&&c.thermal.brewDivider==3&&c.calibration.zeroFlowPerClick==.2225f&&c.calibration.mainsHz==50);
    assert(c.thermal.brewTemp==93&&c.thermal.steamTemp==140&&c.thermal.brewDelta&&c.fill.waitUs==3000000&&c.fill.timeoutUs==8000000&&c.fill.settleUs==1000000&&c.fill.skipTemp==85);
    const auto factory=factoryPlatformDefaults();
    assert(factory.calibration.mainsHz==60&&factory.calibration.zeroFlowPerClick==.2225f&&factory.thermal.brewOffset==8&&factory.requireLocalFill);
    assert(factory.phaseLimits.pressure==9&&factory.phaseLimits.flow==12&&factory.phaseLimits.timeMs==180000&&factory.flowPeriod==50000);
    for(const auto& r:NativeFactoryProfiles)assert(LegacyProgram::validate(r.program,factory.phaseLimits));
    assert(!reviewedStartupConsistent(factory)); // operating limits are separate
    const auto ui=diagnosticInterfaceDefaults();
    assert(!ui.policy.valid()&&!ui.calibration.valid()&&!reviewedStartupConsistent(ui));
    assert(ui.thermal.brewTemp==NativeFactoryProfiles[0].program.temperatureC);
    assert(ui.phaseLimits.pressure==FactoryInterfacePhaseLimits.pressure&&ui.phaseLimits.temperatureMin==FactoryInterfacePhaseLimits.temperatureMin&&ui.phaseLimits.temperatureMax==FactoryInterfacePhaseLimits.temperatureMax);
    assert(gaggia::control::Pressure1015NominalZero==166&&gaggia::control::Pressure1015NominalCountsPerBar==111.11f);
    PumpCalibration nominal{60,.2225f,0,12};
    assert(PumpRegulation(nominal).perClick(9).valid&&!PumpRegulation(nominal).perClick(12).valid&&!usablePumpDomain(nominal));
    assert(defaultBrewTemperatureAllowed(ui.thermal.brewTemp,ui));
    assert(thermalPrefsValid({140,1,16},ui));
    assert(!reviewedStartupConsistent(c)); // defaults alone never constitute approval
    // HOST-ONLY sample values. Never included in the operational target.
    c.policy={1,170,-.2f,12,150000,30000,20000,20000,180000000};c.calibration.minPressure=-.2f;c.calibration.maxPressure=12;
    c.flowPeriod=50000;c.maxFlowInterval=120000;c.phaseLimits={10,12,100,200,180000,85,98};c.fill.maxPressure=4;c.recoveryUs=50000;
    assert(reviewedStartupConsistent(c));
    assert(!usablePumpDomain(c.calibration));
    auto calibrated=c.calibration;calibrated.zeroFlowPerClick=.31f;assert(usablePumpDomain(calibrated));
    calibrated.maxPressure=13;assert(!usablePumpDomain(calibrated));
    auto invalid=c;invalid.phaseLimits.pressure=8;assert(!reviewedStartupConsistent(invalid));
    invalid=c;invalid.phaseLimits.temperatureMin=90;assert(!reviewedStartupConsistent(invalid));
    invalid=c;invalid.phaseLimits.pressure=12;assert(!reviewedStartupConsistent(invalid));
    invalid=c;invalid.thermal.steamTemp=155;assert(!reviewedStartupConsistent(invalid));
    invalid=c;invalid.maxFlowInterval=1;assert(!reviewedStartupConsistent(invalid));
    invalid=c;invalid.policy.maxTemperature=139;assert(!reviewedStartupConsistent(invalid));
    invalid=c;invalid.policy.maxSession=60000000;assert(!reviewedStartupConsistent(invalid));
    invalid=c;invalid.calibration.maxPressure=10.f;assert(reviewedStartupConsistent(invalid)&&usablePumpDomain(invalid.calibration));
    assert(!PumpRegulation(invalid.calibration).perClick(11.f).valid);
    invalid=c;invalid.calibration.maxPressure=8;assert(!reviewedStartupConsistent(invalid));
    ProfileLibrary bank({12,12,100,200,180000,85,98},NativeFactoryProfiles,NativeFactoryCount);
    assert(bank.configureLimits(c.phaseLimits)&&bank.factoryCount()==5);
    ProfileSelection selection;ProfileApi api(bank,selection,{12,12,100,200,180000,85,98},{20,1000000});
    TemporaryProfileApi drafts(bank,{12,12,100,200,180000,85,98},&api);
    api.configureLimits(c.phaseLimits);assert(drafts.configureLimits(c.phaseLimits));
    NativeRecipe r{};assert(r.name.assign("Review",6));r.program.count=1;r.program.phases[0].meta.pressureMode=true;r.program.phases[0].end=11;r.program.phases[0].stop.timeMs=1000;
    char json[2048]{},reply[2048]{};size_t len=0;assert(NativeProfileJson::encode(r,{12,12,100,200,180000,85,98},json,sizeof json,len)==NativeJsonResult::Ok);
    uint32_t id=0;assert(bank.create(0,r.name,r.program,id)==ProfileResult::Invalid);
    const VerifiedAccess full{true,true,true,true,true};
    assert(drafts.handle({ApiMethod::Put,"/api/v1/draft/0","application/json",{json,len}},full,1,reply,sizeof reply).status==400);
    assert(api.handle({ApiMethod::Post,"/api/v1/profiles/0","application/json",{json,len}},full,1,reply,sizeof reply).status==400);
    std::cout<<"PASS: source defaults, incomplete review refusal, five factory profile admission, pressure/temperature/timing cross-validation (host only)\n";
}
