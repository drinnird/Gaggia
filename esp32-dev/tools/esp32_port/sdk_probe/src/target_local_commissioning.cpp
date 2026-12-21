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
    if(ESP.getFlashChipSize()!=4194304UL||!loadReviewedLocalConfig(local.config,local.output,local.delivery))return false;
#if defined(GAGGIA_REVIEWED_RECALIBRATION)
    if(!loadReviewedRuntimeCalibration(local.recalibration))return false;
#endif
#if defined(GAGGIA_REVIEWED_AUTOMATED_PUMP)
    if(!loadReviewedPumpWizard(local.automatedPump))return false;
#endif
    local.ordinaryStorage=true;
    local.delivery.review.requireUsableDomain=true;
    // Only the existing three actuator pads. Verify their output latches are
    // low before boot flash access. This is NOT an external inhibit sensor.
    if(!reviewedStartupConsistent(local.config)||!local.valid()||!local.output.nativeProtectionReviewed||!Pcbv3aActuatorPort::configurePins(local.output))return false;
    permit={true,true,true};return permit.allowed();
#else
    // No fabricated physical approval or provisional fixture limits.
    return false;
#endif
}
#endif
