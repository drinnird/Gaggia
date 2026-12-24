#pragma once
// Controller-owned, count-bounded maintenance request. Only the trusted
// machine owner may populate this field; HTTP never supplies a demand.
#include <cstdint>
namespace gaggia::target {
struct PumpMaintenanceIntent {
    bool engaged=false,run=false;
    unsigned demand=0;
    uint64_t deadline=0,countCeiling=0;
};
}
