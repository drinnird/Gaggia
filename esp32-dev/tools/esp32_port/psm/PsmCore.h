#pragma once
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
    bool configure(unsigned divider) {
        if (divider != 1 && divider != 2) return false;
        divider_ = divider; phase_ = 1; accumulator_ = 0;
        demand_ = 0; enabled_ = false; return true;
    }
    void setDemand(unsigned demand) {
        demand_ = demand > 100 ? 100 : demand;
        // Intentional safety difference from both references: zero demand
        // invalidates the held decision even between divided edges.
        if (demand_ == 0) enabled_ = false;
    }
    void suppressHeldDecision() { enabled_=false; }
    void shiftPhase() { if (phase_ < 255) ++phase_; }
    PsmDecision acceptedEdge() {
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
