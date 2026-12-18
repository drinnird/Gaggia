// Inert compile/link anchor. No actuator or controller integration.
#include "../../target/AdaptiveProfilePreview.h"
using namespace gaggia::target;
extern "C" __attribute__((noinline)) bool gaggia_adaptive_profile_preview_link_check(AdaptiveProfilePreview& a,unsigned op,const Program& p,const PhaseLimits& l,const AdaptiveObservation& s,AdaptiveDecision& d,uint64_t maxAge){
    if(op==0)return a.begin(p,l,s.shot,s.recipeRevision,s.calibrationRevision,maxAge);
    if(op==1)return a.observe(s);
    if(op==2){d=a.capture(s.shot,s.recipeRevision,s.calibrationRevision,s.phase,s.phaseMs,s.nowUs);return true;}
    if(op==3){d=a.previewAt(s.estimatedInflow,s.phaseMs);return true;}
    if(op==4){a.reset();return true;}return false;
}
