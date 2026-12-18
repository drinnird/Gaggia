#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <cmath>
#include <limits>
#include "profiling_phases.h"
#include "measurements.h"
#include "pump.h"
#include "pins_rev_a.h"

using namespace gaggia::rev_a;
static_assert(PIN_PUMP == 25 && PIN_HEATER == 26 && PIN_VALVE == 27);
static_assert(PIN_ZERO_CROSS == 34 && !ZERO_CROSS_HAS_INTERNAL_PULL);
void check(bool pass, const char* label) {
  if (!pass) { std::fprintf(stderr,"FAIL: %s\n",label); std::exit(1); }
  std::printf("PASS: %s\n",label);
}
bool near(float a,float b,float tol=0.0001f) { return std::fabs(a-b)<=tol; }
Phase phase(long duration) {
  Phase result{PHASE_TYPE::PHASE_TYPE_PRESSURE,Transition(2.f,9.f,TransitionCurve::LINEAR,1000),0.f,{}};
  result.stopConditions.time=duration;
  return result;
}
int main(int argc,char** argv) {
  if (argc != 2) return 2;
  if (!std::strcmp(argv[1],"empty")) {
    Profile p; PhaseProfiler profiler(p); return profiler.isFinished()?0:1;
  }
  if (!std::strcmp(argv[1],"finish")) {
    Profile p; p.phases.push_back(phase(1000)); PhaseProfiler profiler(p);
    SensorState s{}; profiler.updatePhase(1000,s);
    // The legacy code stores an invalid current-phase pointer after completion.
    // Dereference explicitly to expose the invalid access with sanitizers.
    volatile float target=profiler.getCurrentPhase().getTarget(); (void)target;
    return profiler.isFinished()?0:1;
  }
  if (!std::strcmp(argv[1],"zero-baseline")) {
    pumpInit(60,0.27f);
    check(!std::isfinite(getPumpFlowPerClick(0)),"B03 reproduced: zero pressure returns nonfinite flow/click");
    return 0;
  }
  if (!std::strcmp(argv[1],"zero-candidate")) {
    for (int hz: {50,60}) {
      pumpInit(hz,0.27f);
      check(near(getPumpFlowPerClick(0),(0.27f-0.045f)*60.f/hz),"B03 candidate: finite analytic zero-pressure limit");
    }
    return 0;
  }
  if (!std::strcmp(argv[1],"sweep")) {
    for (int hz: {50,60}) {
      pumpInit(hz,0.27f);
      for (int i=1;i<=1200;i++) {
        const float p=i/100.f;
        const float value=getPumpFlowPerClick(p);
        if (!std::isfinite(value)) return 1;
        std::printf("%d %.2f %.9g\n",hz,p,value);
      }
    }
    return 0;
  }
  if (std::strcmp(argv[1],"normal")) return 2;
  check(near(mapRange(500,0,1000,2,9,1),5.5f),"linear midpoint");
  check(near(mapRange(2000,0,1000,2,9,1),9),"transition saturates above end");
  check(near(mapRange(0,0,1000,2,9,1,TransitionCurve::INSTANT),9),"instant target");
  ShotSnapshot ss{}; ss.pressure=3;
  auto p=phase(1000); p.target.start=0;
  check(near(p.getTarget(0,ss),3),"legacy zero start selects snapshot (compatibility sentinel)");
  SensorState s{};
  PhaseStopConditions disabled{};
  check(!disabled.isReached(s,1000,ss),"legacy -1 stop sentinel disabled");
  disabled.time=0;
  check(disabled.isReached(s,0,ss),"legacy zero time stop immediately (import hazard)");
  Profile prof; prof.addPhase(phase(1000)); prof.addPhase(phase(2000));
  PhaseProfiler profiler(prof); profiler.updatePhase(0,s);
  check(profiler.getCurrentPhase().getIndex()==0,"initial phase");
  profiler.updatePhase(1000,s);
  check(profiler.getCurrentPhase().getIndex()==1 && profiler.getCurrentPhase().getTimeInPhase()==0,"ordinary phase advance");
  Measurements m(3); m.add({1,100}); m.add({2,200}); m.add({2,300});
  check(near(m.measurementChange().changeSpeed(),5),"repeated sample uses closest distinct value");
  m.clear(); m.add({1,UINT32_MAX-49}); m.add({2,50});
  check(near(m.measurementChange().changeSpeed(),10),"measurement delta survives 32-bit rollover");
  pumpInit(50,0.27f);
  check(near(getPumpFlow(getClicksPerSecondForFlow(5,2),2),5),"pump inverse roundtrip at 2 bar");
  check(near(getClicksPerSecondForFlow(10,9),50),"pump command caps at 50 CPS");
  check(near(getClicksPerSecondForFlow(0,0),0),"zero flow command");
  return 0;
}
