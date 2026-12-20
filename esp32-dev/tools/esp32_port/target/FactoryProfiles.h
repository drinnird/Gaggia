#pragma once
#include "ProfileLibrary.h"
namespace gaggia::target {
// Immutable native variants of the five retained Gen3 source transcriptions.
// NS means no scale. These are explicit adaptations, not Gen3 equivalents.
// Global measured-weight suggestions are never armed. Native time/pressure/
// water exits and the physical switch remain operative; all machine limits,
// output authorization and normal profile validation remain unchanged.
// Adaptive (native) retains its existing fixed-sequence translation (not learning).
inline constexpr ProfileRecord NativeFactoryProfiles[]={
// IUIUIU Classic: retained source transcription SHA-256 27a3425683a9668521d597af043febc3d4bfa042e2323f9ed6ed8a100c8f49f7
// Original measured-weight suggestion: 36 g; not armed.
[]() constexpr {
    ProfileRecord r{};r.id=ProfileLibrary::FactoryIdBase+1;r.revision=1;
    constexpr char name[]="IUIUIU Classic NS";r.name.size=sizeof(name)-1;
    for(size_t i=0;i<r.name.size;++i)r.name.bytes[i]=name[i];
    r.program.count=4;r.program.temperatureC=93.0f;
    // Phase 1: omit measured-weight exit (4 g); retain bounded non-weight exits.
    {auto& p=r.program.phases[0];p.meta.pressureMode=false;
    p.start=-1.0f;p.end=3.0f;p.restriction=4.0f;
    p.curve=Curve::Instant;p.transitionMs=0;p.stop.timeMs=20000;
    p.stop.pressureAbove=4.0f;p.stop.pressureBelow=-1.0f;p.stop.flowAbove=-1.0f;p.stop.flowBelow=-1.0f;p.stop.water=60.0f;}
    {auto& p=r.program.phases[1];p.meta.pressureMode=false;
    p.start=-1.0f;p.end=0.0f;p.restriction=-1.0f;
    p.curve=Curve::Instant;p.transitionMs=0;p.stop.timeMs=30000;
    p.stop.pressureAbove=-1.0f;p.stop.pressureBelow=2.0f;p.stop.flowAbove=-1.0f;p.stop.flowBelow=-1.0f;p.stop.water=-1.0f;}
    {auto& p=r.program.phases[2];p.meta.pressureMode=true;
    p.start=-1.0f;p.end=7.5f;p.restriction=-1.0f;
    p.curve=Curve::EaseOut;p.transitionMs=5000;p.stop.timeMs=5000;
    p.stop.pressureAbove=-1.0f;p.stop.pressureBelow=-1.0f;p.stop.flowAbove=-1.0f;p.stop.flowBelow=-1.0f;p.stop.water=-1.0f;}
    {auto& p=r.program.phases[3];p.meta.pressureMode=true;
    p.start=7.5f;p.end=6.0f;p.restriction=3.0f;
    p.curve=Curve::EaseInOut;p.transitionMs=4000;p.stop.timeMs=-1;
    p.stop.pressureAbove=-1.0f;p.stop.pressureBelow=-1.0f;p.stop.flowAbove=-1.0f;p.stop.flowBelow=-1.0f;p.stop.water=-1.0f;}
    return r;
}(),
// Londinium: retained source transcription SHA-256 d1fe820007f907dfc0801168547be04fd4fbfe1ae366587ecf3f98dc279a846e
// Original measured-weight suggestion: 40 g; not armed.
[]() constexpr {
    ProfileRecord r{};r.id=ProfileLibrary::FactoryIdBase+2;r.revision=1;
    constexpr char name[]="Londinium 8mLs";r.name.size=sizeof(name)-1;
    for(size_t i=0;i<r.name.size;++i)r.name.bytes[i]=name[i];
    r.program.count=5;r.program.temperatureC=92.0f;
    // Initial flow target reduced from 9 to 8 mL/s; no limit increase.
    {auto& p=r.program.phases[0];p.meta.pressureMode=false;
    p.start=-1.0f;p.end=8.0f;p.restriction=4.0f;
    p.curve=Curve::Instant;p.transitionMs=0;p.stop.timeMs=10000;
    p.stop.pressureAbove=4.0f;p.stop.pressureBelow=-1.0f;p.stop.flowAbove=-1.0f;p.stop.flowBelow=-1.0f;p.stop.water=65.0f;}
    {auto& p=r.program.phases[1];p.meta.pressureMode=false;
    p.start=-1.0f;p.end=0.0f;p.restriction=-1.0f;
    p.curve=Curve::Instant;p.transitionMs=0;p.stop.timeMs=10000;
    p.stop.pressureAbove=-1.0f;p.stop.pressureBelow=0.69999999f;p.stop.flowAbove=-1.0f;p.stop.flowBelow=-1.0f;p.stop.water=-1.0f;}
    {auto& p=r.program.phases[2];p.meta.pressureMode=true;
    p.start=-1.0f;p.end=9.0f;p.restriction=-1.0f;
    p.curve=Curve::EaseOut;p.transitionMs=1000;p.stop.timeMs=1000;
    p.stop.pressureAbove=-1.0f;p.stop.pressureBelow=-1.0f;p.stop.flowAbove=-1.0f;p.stop.flowBelow=-1.0f;p.stop.water=-1.0f;}
    {auto& p=r.program.phases[3];p.meta.pressureMode=true;
    p.start=-1.0f;p.end=9.0f;p.restriction=3.0f;
    p.curve=Curve::Instant;p.transitionMs=0;p.stop.timeMs=4000;
    p.stop.pressureAbove=-1.0f;p.stop.pressureBelow=-1.0f;p.stop.flowAbove=-1.0f;p.stop.flowBelow=-1.0f;p.stop.water=-1.0f;}
    {auto& p=r.program.phases[4];p.meta.pressureMode=true;
    p.start=9.0f;p.end=3.0f;p.restriction=3.0f;
    p.curve=Curve::EaseInOut;p.transitionMs=20000;p.stop.timeMs=-1;
    p.stop.pressureAbove=-1.0f;p.stop.pressureBelow=-1.0f;p.stop.flowAbove=-1.0f;p.stop.flowBelow=-1.0f;p.stop.water=-1.0f;}
    return r;
}(),
// Adaptive: retained native translation, source SHA-256 85dbbc0852e3e8e4b9372f40ad49fc90e1b9abac5abe1a6fd90a0616eb13937a
// Original measured-weight suggestion: 33 g; not armed.
[]() constexpr {
    ProfileRecord r{};r.id=ProfileLibrary::FactoryIdBase+3;r.revision=1;
    constexpr char name[]="Adaptive (native)";r.name.size=sizeof(name)-1;
    for(size_t i=0;i<r.name.size;++i)r.name.bytes[i]=name[i];
    r.program.count=4;r.program.temperatureC=93.0f;
    {auto& p=r.program.phases[0];p.meta.pressureMode=false;
    p.start=-1.0f;p.end=7.0f;p.restriction=3.0f;
    p.curve=Curve::Instant;p.transitionMs=0;p.stop.timeMs=20000;
    p.stop.pressureAbove=3.0f;p.stop.pressureBelow=-1.0f;p.stop.flowAbove=-1.0f;p.stop.flowBelow=-1.0f;p.stop.water=60.0f;}
    {auto& p=r.program.phases[1];p.meta.pressureMode=true;
    p.start=-1.0f;p.end=3.0f;p.restriction=-1.0f;
    p.curve=Curve::Instant;p.transitionMs=0;p.stop.timeMs=6000;
    p.stop.pressureAbove=-1.0f;p.stop.pressureBelow=-1.0f;p.stop.flowAbove=-1.0f;p.stop.flowBelow=-1.0f;p.stop.water=-1.0f;}
    {auto& p=r.program.phases[2];p.meta.pressureMode=true;
    p.start=-1.0f;p.end=9.0f;p.restriction=-1.0f;
    p.curve=Curve::Linear;p.transitionMs=5000;p.stop.timeMs=5000;
    p.stop.pressureAbove=-1.0f;p.stop.pressureBelow=-1.0f;p.stop.flowAbove=-1.0f;p.stop.flowBelow=-1.0f;p.stop.water=-1.0f;}
    {auto& p=r.program.phases[3];p.meta.pressureMode=false;
    p.start=-1.0f;p.end=2.5f;p.restriction=9.0f;
    p.curve=Curve::Linear;p.transitionMs=25000;p.stop.timeMs=-1;
    p.stop.pressureAbove=-1.0f;p.stop.pressureBelow=-1.0f;p.stop.flowAbove=-1.0f;p.stop.flowBelow=-1.0f;p.stop.water=-1.0f;}
    return r;
}(),
// Filter 2.1: retained source transcription SHA-256 0216f9423f4be934ceccc4c9139c40dcaecb655244a29105dc5de3d4e8d40abb
// Original measured-weight suggestion: 36 g; not armed.
[]() constexpr {
    ProfileRecord r{};r.id=ProfileLibrary::FactoryIdBase+4;r.revision=1;
    constexpr char name[]="Filter 2.1 NS";r.name.size=sizeof(name)-1;
    for(size_t i=0;i<r.name.size;++i)r.name.bytes[i]=name[i];
    r.program.count=3;r.program.temperatureC=89.0f;
    {auto& p=r.program.phases[0];p.meta.pressureMode=false;
    p.start=-1.0f;p.end=4.0f;p.restriction=1.0f;
    p.curve=Curve::Instant;p.transitionMs=0;p.stop.timeMs=15000;
    p.stop.pressureAbove=1.0f;p.stop.pressureBelow=-1.0f;p.stop.flowAbove=-1.0f;p.stop.flowBelow=-1.0f;p.stop.water=60.0f;}
    // Phase 2: omit measured-weight exit (45 g); retain bounded non-weight exits.
    // Shorten original 90 s hold to 60 s; no scale-equivalence claim.
    {auto& p=r.program.phases[1];p.meta.pressureMode=false;
    p.start=-1.0f;p.end=0.2f;p.restriction=-1.0f;
    p.curve=Curve::Instant;p.transitionMs=0;p.stop.timeMs=60000;
    p.stop.pressureAbove=-1.0f;p.stop.pressureBelow=-1.0f;p.stop.flowAbove=-1.0f;p.stop.flowBelow=-1.0f;p.stop.water=-1.0f;}
    {auto& p=r.program.phases[2];p.meta.pressureMode=false;
    p.start=0.2f;p.end=3.0f;p.restriction=9.0f;
    p.curve=Curve::EaseInOut;p.transitionMs=10000;p.stop.timeMs=-1;
    p.stop.pressureAbove=-1.0f;p.stop.pressureBelow=-1.0f;p.stop.flowAbove=-1.0f;p.stop.flowBelow=-1.0f;p.stop.water=-1.0f;}
    return r;
}(),
// Blooming espresso: retained source transcription SHA-256 c345989a2b9ed18ea3e2f8d512bc34746b495bdb857df1d30b4fb633e350d5da
// Original measured-weight suggestion: 36 g; not armed.
[]() constexpr {
    ProfileRecord r{};r.id=ProfileLibrary::FactoryIdBase+5;r.revision=1;
    constexpr char name[]="Blooming esp. NS";r.name.size=sizeof(name)-1;
    for(size_t i=0;i<r.name.size;++i)r.name.bytes[i]=name[i];
    r.program.count=4;r.program.temperatureC=93.0f;
    {auto& p=r.program.phases[0];p.meta.pressureMode=false;
    p.start=-1.0f;p.end=4.0f;p.restriction=7.0f;
    p.curve=Curve::Instant;p.transitionMs=0;p.stop.timeMs=20000;
    p.stop.pressureAbove=7.0f;p.stop.pressureBelow=-1.0f;p.stop.flowAbove=-1.0f;p.stop.flowBelow=-1.0f;p.stop.water=65.0f;}
    // Phase 2: omit measured-weight exit (5 g); retain bounded non-weight exits.
    {auto& p=r.program.phases[1];p.meta.pressureMode=false;
    p.start=-1.0f;p.end=0.0f;p.restriction=-1.0f;
    p.curve=Curve::Instant;p.transitionMs=0;p.stop.timeMs=30000;
    p.stop.pressureAbove=-1.0f;p.stop.pressureBelow=0.60000002f;p.stop.flowAbove=-1.0f;p.stop.flowBelow=-1.0f;p.stop.water=-1.0f;}
    {auto& p=r.program.phases[2];p.meta.pressureMode=false;
    p.start=-1.0f;p.end=2.0f;p.restriction=-1.0f;
    p.curve=Curve::EaseOut;p.transitionMs=5000;p.stop.timeMs=5000;
    p.stop.pressureAbove=-1.0f;p.stop.pressureBelow=-1.0f;p.stop.flowAbove=-1.0f;p.stop.flowBelow=-1.0f;p.stop.water=-1.0f;}
    {auto& p=r.program.phases[3];p.meta.pressureMode=false;
    p.start=-1.0f;p.end=2.0f;p.restriction=9.0f;
    p.curve=Curve::Instant;p.transitionMs=0;p.stop.timeMs=-1;
    p.stop.pressureAbove=-1.0f;p.stop.pressureBelow=-1.0f;p.stop.flowAbove=-1.0f;p.stop.flowBelow=-1.0f;p.stop.water=-1.0f;}
    return r;
}()};
inline constexpr size_t NativeFactoryCount=sizeof(NativeFactoryProfiles)/sizeof(NativeFactoryProfiles[0]);
} // namespace gaggia::target
