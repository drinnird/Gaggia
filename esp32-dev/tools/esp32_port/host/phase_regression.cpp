#include <cassert>
#include <cmath>
#include <iostream>
#include <random>
#include "profiling_phases.h"

static Phase makePhase(long duration, float start=2, float end=9) {
  Phase p{PHASE_TYPE::PHASE_TYPE_PRESSURE, Transition(start,end,TransitionCurve::LINEAR,1000), -1.f,{}};
  p.stopConditions.time=duration;
  return p;
}

// Fixed seed, ordinary valid profiles. Never reach natural completion in the
// baseline trace because its final-phase read is undefined behavior.
static void trace() {
  std::mt19937 rng(1248);
  for (unsigned trial=0;trial<100;trial++) {
    Profile p;
    for (unsigned i=0;i<5;i++) {
      auto phase=makePhase(rng()%1000, float(rng()%9), float(rng()%9+1));
      phase.target.curve=static_cast<TransitionCurve>(rng()%5);
      p.addPhase(phase);
    }
    p.addPhase(makePhase(-1));
    PhaseProfiler pp(p); SensorState s{};
    for (uint32_t t=0;t<6000;t+=37) {
      s.smoothedPressure=float(rng()%100)/10; s.smoothedPumpFlow=float(rng()%50)/10;
      pp.updatePhase(t,s); auto& phase=pp.getCurrentPhase();
      assert(!pp.isFinished());
      std::cout<<trial<<' '<<t<<' '<<phase.getIndex()<<' '<<phase.getTimeInPhase()<<' '<<phase.getTarget()<<' '<<phase.getRestriction()<<'\n';
    }
  }
}
#ifdef CANDIDATE
static void regressions() {
  SensorState s{};
  Profile empty;
  PhaseProfiler ep(empty);
  assert(ep.isFinished() && !ep.getCurrentPhase().isValid());
  ep.reset(); ep.updatePhase(0,s);
  assert(ep.isFinished());
  assert(ep.getCurrentPhase().getTarget()==0);
  empty.addPhase(makePhase(1000)); ep.updatePhase(0,s); assert(ep.isFinished());
  ep.reset(); ep.updatePhase(0,s); assert(!ep.isFinished() && ep.getCurrentPhase().isValid());
  ep.updatePhase(1000,s); assert(ep.isFinished() && ep.getCurrentPhase().getIndex()==0);
  assert(ep.getCurrentPhase().getTimeInPhase()==0);
  const float finalTarget=ep.getCurrentPhase().getTarget();
  ep.updatePhase(2000,s); assert(ep.isFinished() && ep.getCurrentPhase().getTarget()==finalTarget);
  // No dangling vector or snapshot pointers after clear/reallocation.
  auto copied=ep.getCurrentPhase(); empty.clear();
  for(int i=0;i<1024;i++) empty.addPhase(makePhase(0));
  assert(copied.getTarget()==finalTarget);
  assert(ep.isFinished()); ep.reset(); ep.updatePhase(0,s);
  assert(ep.isFinished() && ep.getCurrentPhase().getIndex()==1023);
  // Copy snapshots out of a temporary object's lifetime.
  auto detached=CurrentPhase(0,makePhase(1000,0,9),100,ShotSnapshot{});
  assert(std::isfinite(detached.getTarget()));
  // Early global stop must retain actual phase index, not the last phase index.
  Profile p; p.addPhase(makePhase(10000)); p.addPhase(makePhase(10000)); p.globalStopConditions.time=1000;
  PhaseProfiler pp(p); pp.updatePhase(1000,s); assert(pp.isFinished()); assert(pp.getCurrentPhase().getIndex()==0);
  p.globalStopConditions.time=-1; pp.updatePhase(1100,s); assert(pp.isFinished());
  pp.reset(); pp.updatePhase(1100,s); assert(!pp.isFinished());
  // Shorten active vector after phase advance: next update is terminal.
  p.phases[0].stopConditions.time=0; pp.reset(); pp.updatePhase(0,s); assert(pp.getCurrentPhase().getIndex()==1);
  p.phases.resize(1); pp.updatePhase(1,s); assert(pp.isFinished() && !pp.getCurrentPhase().isValid());
  std::cout<<"PASS: empty, reset, single/final, 1024 immediate phases, copy lifetime, early global stop, shortened profile, latched finish\n";
}
#endif
int main(int argc,char**) {
#ifdef CANDIDATE
  if(argc>1) { regressions(); return 0; }
#endif
  (void)argc; trace();
}
