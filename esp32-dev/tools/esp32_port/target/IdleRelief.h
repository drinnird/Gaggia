#pragma once
#include <cstdint>
#include <cmath>
namespace gaggia::target {
// Shared adaptive relief status and diagnostics. The legacy idle timer is removed.
// All actuator authorization and sensor validation remain with MachineShadow.
// Diagnostic counters are RAM-only, not proof of valve motion or manual venting.
struct ReliefDiagnostics {
    uint64_t routineStarts=0, guardStarts=0, routineExhaustions=0, guardExhaustions=0, lowPressureRecoveries=0;
};
struct ReliefView {
    bool active=false; int countdown=-1; bool inhibitHeat=false, highIdlePressure=false;
    uint64_t remainingUs=0;
    bool routineExhausted=false, guardExhausted=false, inputInvalid=false;
};
}
