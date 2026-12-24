#pragma once
#include "../psm/TimingInline.h"
#include <cstdint>
namespace gaggia::target {
// Shadow-only phase predictor. Provisional window, not measured detector jitter.
// A timestamp inside the acceptance window is indistinguishable from a real
// edge without more signal information. Never move phase on a rejected edge.
class LinePhase {
public:
    GAGGIA_TIMING_INLINE bool begin(uint64_t edge,uint64_t period){
        valid_=false;
        if(period<1000||period>100000||edge>UINT64_MAX-period)return false;
        period_=period; window_=static_cast<uint32_t>(period)*6u/100u; next_=edge+period; valid_=true;return true;
    }
    GAGGIA_TIMING_INLINE bool overdue(uint64_t now)const{return valid_&&now>next_&&now-next_>window_;}
    GAGGIA_TIMING_INLINE bool accepts(uint64_t now)const{
        return valid_&&(now>=next_?now-next_<=window_:next_-now<=window_);
    }
    GAGGIA_TIMING_INLINE bool commit(uint64_t now){
        if(!accepts(now))return false;
        // Correct only half of observed phase error; avoid tracking each jitter
        // excursion as a new origin. Arithmetic is checked near clock overflow.
        auto corrected=now>=next_?next_+(now-next_)/2:next_-(next_-now)/2;
        if(corrected>UINT64_MAX-period_){valid_=false;return false;}
        next_=corrected+period_;return true;
    }
private:
    bool valid_=false;uint64_t period_=0,window_=0,next_=0;
};
}
