// Concrete boot adapter for the existing PCBv3a/Rev-B board. The reviewed
// configuration is a build input, never a web/serial command or fixture fallback.
#include "local_commissioning.h"
#include "legacy_startup_defaults.h"
#if defined(GAGGIA_LOCAL_COMMISSIONED_RUNTIME) && GAGGIA_LOCAL_COMMISSIONED_RUNTIME == 1
#include <Arduino.h>
#if __has_include("reviewed_local_config.h")
#include "reviewed_local_config.h"
#endif
extern "C" bool gaggia_read_local_commissioning(gaggia::target::BootStoragePermit& permit,gaggia::target::LocalCommissioning& local){
    using namespace gaggia::target;permit={};local={};
#if __has_include("reviewed_local_config.h")
    local.config=legacyStartupDefaults();
    local.config.requireLocalFill=true;
    if(ESP.getFlashChipSize()!=4194304UL||!loadReviewedLocalConfig(local.config,local.output,local.delivery)){Serial.println("Commissioning blocked: flash layout or reviewed machine configuration invalid.");return false;}
#if defined(GAGGIA_REVIEWED_RECALIBRATION)
    if(!loadReviewedRuntimeCalibration(local.recalibration))return false;
#endif
#if defined(GAGGIA_REVIEWED_AUTOMATED_PUMP)
    if(!loadReviewedPumpWizard(local.automatedPump))return false;
#endif
    if(!local.delivery.allowFactoryBaseline&&(!local.recalibration.reviewed||!local.recalibration.pressure.valid())){Serial.println("Commissioning blocked: reviewed pressure sensitivity and tare limits required.");return false;}
    local.config.requireLocalFill=true;
    local.ordinaryStorage=true;
    local.delivery.review.requireUsableDomain=true;
    if(local.delivery.allowFactoryBaseline&&!usablePumpDomain(local.config.calibration)){Serial.println("Factory pump model incompatible with reviewed pressure domain.");return false;}
    // Only the existing three actuator pads. Verify their output latches are
    // low before boot flash access. This is NOT an external inhibit sensor.
    if(!reviewedStartupConsistent(local.config)||!local.valid()||!local.output.nativeProtectionReviewed||!Pcbv3aActuatorPort::configurePins(local.output)){Serial.println("Commissioning blocked: startup, delivery or output approval invalid.");return false;}
    permit={true,true,true};return permit.allowed();
#else
    // No fabricated physical approval or provisional fixture limits.
    Serial.println("Commissioning blocked: reviewed_local_config.h missing.");return false;
#endif
}
#endif
