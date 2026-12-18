#pragma once
#include "TimingInline.h"
#include <cstdint>

// Host-testable modulation decision model ONLY. No GPIO or timer operations.
// Adaptation of Banoz PSM 8a920d6 and GaggiMate PSM main source reviewed
// 2026-12-16. See provenance.md. Not an actuator driver.
namespace gaggia {
struct PsmDecision {
    bool enabled;
    bool counted;
};
class PsmCore {
public:
    // Retain legacy initial divider counter (1) for trace comparison.
    GAGGIA_TIMING_INLINE bool configure(unsigned divider) {
        if (divider != 1 && divider != 2) return false;
        divider_ = divider; phase_ = 1; accumulator_ = 0;
        demand_ = 0; enabled_ = false; return true;
    }
    GAGGIA_TIMING_INLINE void setDemand(unsigned demand) {
        demand_ = demand > 100 ? 100 : demand;
        // Intentional safety difference from both references: zero demand
        // invalidates the held decision even between divided edges.
        if (demand_ == 0) enabled_ = false;
    }
    GAGGIA_TIMING_INLINE void suppressHeldDecision() { enabled_=false; }
    GAGGIA_TIMING_INLINE void shiftPhase() { if (phase_ < 255) ++phase_; }
    GAGGIA_TIMING_INLINE PsmDecision acceptedEdge() {
        bool counted = false;
        if (phase_ >= divider_ - 1) {
            phase_ -= divider_ - 1;
            accumulator_ += demand_;
            enabled_ = accumulator_ >= 100;
            if (enabled_) { accumulator_ -= 100; counted = true; }
        } else {
            ++phase_;
        }
        return {enabled_, counted};
    }
private:
    unsigned divider_ = 1, phase_ = 1, accumulator_ = 0, demand_ = 0;
    bool enabled_ = false;
};
}
