#pragma once
#include "../../target/EnrollmentTransaction.h"
#include "../../target/DeliveryCalibrationJournal.h"
#include "../../target/RuntimeStorageHandoff.h"
#include "../../target/OperationalBoot.h"
#include "pcbv3a_actuator_port.h"
#include "../../target/RuntimeCalibration.h"
#include "../../target/OperationalPumpLink.h"
namespace gaggia::target {
// The caller must be local, trusted and serialized before setup tasks launch.
// Ordinary PCBv3a mode uses the existing controller-owned output-off
// storage window. The older encrypted/external-authority option is retained
// for historical fixtures; it is not required by the native mode.
struct LocalCommissioning {
    MachineSettings config{};
    Pcbv3aOutputApproval output{};
    DeliveryBootInput delivery{};
    RuntimeStorageAuthority maintenance{};
    EnrollmentAuthority enrollment{};
    RuntimeCalibrationPolicy recalibration{};
    wizard::OperationalPumpPolicy automatedPump{};
    bool ordinaryStorage=true; // default for PCBv3a: no encryption key or counter
    const StoredEnrollmentInput* initialEnrollment=nullptr; // explicit local identity-only replacement, optional
    bool valid()const{return output.allowed()&&delivery.startupAllowed()&&(ordinaryStorage||(maintenance.valid()&&maintenance.held(maintenance.context)&&enrollment.valid()&&enrollment.held(enrollment.context)))&&(!initialEnrollment||(initialEnrollment->offline&&validStoredEnrollment(*initialEnrollment)));}
};
}
extern "C" unsigned gaggia_local_commissioned_boot(const gaggia::target::BootStoragePermit&,const gaggia::target::LocalCommissioning&,gaggia::target::DeliveryPreview&);
// Concrete target_local_commissioning.cpp adapter for the opt-in setup.
// Reviewed local configuration and measured references must be supplied;
// no synthetic fixture or automatic qualification.
extern "C" bool gaggia_read_local_commissioning(gaggia::target::BootStoragePermit&,gaggia::target::LocalCommissioning&);
