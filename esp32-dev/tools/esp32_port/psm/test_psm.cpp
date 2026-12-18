#include "PsmCore.h"
#include <cassert>
#include <iostream>
// Independent transcription of steady-demand legacy decision recurrence;
// no gate timeout, stopAfter, startup frequency measurement or GPIO.
struct Legacy {
    unsigned div, phase=1, acc=0;
    bool on=false;
    gaggia::PsmDecision edge(unsigned demand) {
        bool count=false;
        if (phase >= div-1) {
            phase -= div-1;
            acc += demand;
            on = acc >= 100;
            if (on) { acc -= 100; count=true; }
        } else ++phase;
        return {on,count};
    }
};
int main() {
    unsigned compared=0;
    for(unsigned div: {1u,2u}) for(unsigned power=0;power<=100;++power) {
        gaggia::PsmCore core; assert(core.configure(div)); Legacy ref{div};
        core.setDemand(power); unsigned counts=0, decisions=0;
        for(unsigned i=0;i<2000;++i) {
            auto a=core.acceptedEdge(), b=ref.edge(power);
            assert(a.enabled==b.enabled && a.counted==b.counted);
            counts+=a.counted; ++compared;
        }
        decisions=2000/div;
        assert(counts==decisions*power/100);
    }
    gaggia::PsmCore core; assert(!core.configure(0)); assert(!core.configure(3));
    assert(core.configure(2)); core.setDemand(100);
    assert(core.acceptedEdge().enabled); core.setDemand(0);
    auto off=core.acceptedEdge(); assert(!off.enabled && !off.counted);
    assert(!core.acceptedEdge().enabled);
    assert(core.configure(1)); core.setDemand(200); assert(core.acceptedEdge().counted);
    std::cout << compared << " steady-demand edge decisions matched; count, clamp, divider and OFF tests passed\n";
}
