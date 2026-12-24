#include "Gen3Compatibility.h"
#include "ProfileEditor.h"
#include "ProfileSelection.h"
#include <cassert>
#include <iostream>
#include <string>
using namespace gaggia::target;
constexpr Gen3ScreenPolicy policy{80000,100000,12000,8000,180000,200000,100000,30000,5000};
constexpr PhaseLimits limits{12,8,100,200,180000};
static bool has(uint32_t x,Gen3Gap g){return (x&gap(g))!=0;}
static std::string make(const std::string& phase,const std::string& extra="",const std::string& name="test"){
    return "{\"name\":\""+name+"\",\"waterTemperature\":93,\"phases\":["+phase+"]"+extra+"}";
}
static const std::string simple=R"({"type":"PRESSURE","target":{"end":9,"curve":"INSTANT"},"stopConditions":{"time":30000}})";
static Gen3CompatibilityReport analyze(const std::string& s,Gen3Preview& p){return Gen3Compatibility::analyze(s.data(),s.size(),policy,p);}
static void testAudit(){
    static_assert(!Gen3CompatibilityReport::executable);
    Gen3Preview p{};auto r=analyze(make(simple),p);assert(r.screening==Gen3ScreenResult::PreviewOnly&&r.phases==1&&r.activePhases==1);
    assert(has(r.profile,Gen3Gap::GlobalTemperature)&&has(r.profile,Gen3Gap::PredictiveMetadata)&&has(r.profile,Gen3Gap::GlobalStopSemantics));
    assert(has(r.phase[0],Gen3Gap::ZeroOrMissingStop)&&has(r.phase[0],Gen3Gap::StopComparisonSemantics));
    assert(!has(r.phase[0],Gen3Gap::FloatRepresentation)&&!has(r.phase[0],Gen3Gap::TimeRepresentation));
    const auto rich=R"({"name":"fill","type":"FLOW","target":{"start":0,"end":2,"time":0,"volume":10,"curve":"LINEAR"},"skip":true,"restriction":3,"waterTemperature":91,"stopConditions":{"weight":4,"waterPumpedInPhase":5}})";
    r=analyze(make(std::string(rich)+","+simple,R"(,"recipe":{"coffeeIn":18,"coffeeOut":36,"ratio":2},"globalStopConditions":{"switchToManualPressureCtrl":true,"weight":36,"waterPumped":80})"),p);
    assert(r.phases==2&&r.activePhases==1&&r.screening==Gen3ScreenResult::Unsupported);
    for(auto g:{Gen3Gap::SkippedPhase,Gen3Gap::PhaseTemperature,Gen3Gap::PhaseName,Gen3Gap::VolumeRamp,Gen3Gap::DynamicRampStart,Gen3Gap::WeightSemantics,Gen3Gap::VolumeSemantics,Gen3Gap::RampCurveSemantics,Gen3Gap::RestrictionSemantics})assert(has(r.phase[0],g));
    for(auto g:{Gen3Gap::RecipeMetadata,Gen3Gap::GlobalManual,Gen3Gap::WeightSemantics,Gen3Gap::VolumeSemantics})assert(has(r.profile,g));
    r=analyze(make(R"({"type":"FLOW","target":{"end":1e-50,"curve":"LINEAR"}})"),p);
    for(auto g:{Gen3Gap::FloatRepresentation,Gen3Gap::MissingRampDuration,Gen3Gap::NoPhaseStop,Gen3Gap::DynamicRampStart})assert(has(r.phase[0],g));
    r=analyze(make(R"({"type":"PRESSURE","target":{"end":9,"time":4294967295,"curve":"LINEAR"},"stopConditions":{"time":2147483648}})",R"(,"globalStopConditions":{"time":2147483648})"),p);
    assert(r.screening==Gen3ScreenResult::OutsidePolicy&&has(r.profile,Gen3Gap::TimeRepresentation)&&has(r.phase[0],Gen3Gap::TimeRepresentation));
    r=analyze(make(R"({"type":"MANUAL"})"),p);assert(has(r.phase[0],Gen3Gap::ManualPhase));
    for(size_t count:{1u,16u,17u,32u}){std::string phases;for(size_t i=0;i<count;++i){if(i)phases+=",";phases+=simple;}r=analyze(make(phases),p);assert(r.phases==count&&has(r.profile,Gen3Gap::NativePhaseCapacity)==(count>16));}
    for(size_t n:{95u,96u,97u,128u}){r=analyze(make(simple,"",std::string(n,'x')),p);assert(has(r.profile,Gen3Gap::NativeNameCapacity)==(n>96));}
    std::string unicode;for(int i=0;i<48;++i)unicode+="\\u00e9";r=analyze(make(simple,"",unicode),p);assert(!has(r.profile,Gen3Gap::NativeNameCapacity));unicode+="\\u00e9";r=analyze(make(simple,"",unicode),p);assert(has(r.profile,Gen3Gap::NativeNameCapacity));
    const auto raw=make(simple);for(size_t i=0;i<raw.size();++i){r=Gen3Compatibility::analyze(raw.data(),i,policy,p);assert(r.screening==Gen3ScreenResult::Invalid&&!r.phases&&!r.profile&&!p.count);for(auto f:r.phase)assert(!f);}
    r=Gen3Compatibility::analyze(raw.data(),raw.size(),{},p);assert(r.screening==Gen3ScreenResult::InvalidPolicy&&!r.profile&&!p.count);
    std::cout<<"Gen3 compatibility: native capacity and decoded-name boundaries, all feature-gap categories, exact time and positive underflow checks, "<<raw.size()<<" truncated prefixes; preview-only.\n";
}
static std::string native(float target){NativeRecipe v{};assert(v.name.assign("Double",6));v.program.count=1;v.program.phases[0].end=target;v.program.phases[0].stop.timeMs=30000;
    std::array<char,4096> bytes{};size_t n=0;assert(NativeProfileJson::encode(v,limits,bytes.data(),bytes.size(),n)==NativeJsonResult::Ok);return {bytes.data(),n};}
static void testEdit(){
    ProfileLibrary bank(limits);ProfileEditor edit(bank,limits);ProfileSelection selection;
    const auto a=native(2),b=native(3);auto r=edit.create(0,a.data(),a.size());assert(r.status==EditStatus::Ok&&r.generation==1&&r.id==1&&r.revision==1&&edit.dirty(0));
    uint32_t ticket=0;assert(selection.submit(bank,1,1,1,ticket)==ProfileResult::Ok&&ticket);
    auto bad=edit.replace(1,1,1,"{}",2);assert(bad.status==EditStatus::Invalid&&bank.generation()==1);
    r=edit.replace(1,1,1,b.data(),b.size());assert(r.status==EditStatus::Ok&&r.revision==2&&r.generation==2&&bank.find(1)->program.phases[0].end==3);
    assert(edit.replace(1,1,1,a.data(),a.size()).status==EditStatus::Conflict);
    assert(edit.replace(2,1,1,a.data(),a.size()).status==EditStatus::Conflict);
    assert(edit.replace(2,8,1,a.data(),a.size()).status==EditStatus::Missing);
    assert(edit.create(2,"{}",2).status==EditStatus::Invalid);
    std::string oversize(16385,' ');assert(edit.create(2,oversize.data(),oversize.size()).status==EditStatus::TooLarge);
    std::array<char,4096> bytes{};size_t n=999;
    assert(edit.exportRecipe(1,1,2,bytes.data(),bytes.size(),n).status==EditStatus::Conflict&&!n);
    assert(edit.exportRecipe(2,1,1,bytes.data(),bytes.size(),n).status==EditStatus::Conflict&&!n);
    assert(edit.exportRecipe(2,1,2,bytes.data(),1,n).status==EditStatus::NoSpace&&!n);
    assert(edit.exportRecipe(2,1,2,bytes.data(),bytes.size(),n).status==EditStatus::Ok&&std::string(bytes.data(),n)==b);
    assert(edit.favorite(2,0,1).status==EditStatus::Ok&&bank.generation()==3&&bank.favorite(0)==1);
    assert(edit.favorite(3,0,1).status==EditStatus::Ok&&bank.generation()==3);
    assert(edit.erase(3,1,1).status==EditStatus::Conflict&&bank.generation()==3);
    assert(edit.erase(3,1,2).status==EditStatus::Ok&&bank.generation()==4&&!bank.favorite(0)&&!bank.count());
    assert(!edit.dirty(4));
    for(unsigned i=0;i<8;++i)assert(edit.create(bank.generation(),a.data(),a.size()).status==EditStatus::Ok);
    auto gen=bank.generation();assert(edit.create(gen,a.data(),a.size()).status==EditStatus::Full&&bank.generation()==gen);
    // Full service transaction cycles, exact optimistic concurrency, no implicit selection.
    for(unsigned i=0;i<1000;++i){auto id=bank.at(0)->id;auto rev=bank.at(0)->revision;gen=bank.generation();
        assert(edit.replace(gen,id,rev,b.data(),b.size()).status==EditStatus::Ok);
        assert(edit.erase(gen,id,rev).status==EditStatus::Conflict);
        assert(edit.erase(gen+1,id,rev+1).status==EditStatus::Ok);
        assert(edit.create(gen+2,a.data(),a.size()).status==EditStatus::Ok);
        assert(bank.count()==8&&bank.generation()==gen+3);
    }
    std::cout<<"Native editor: 1000 edit/delete/create transaction cycles, 1000 stale-delete rejections, malformed/oversize/stale input, full library, export capacity, favorite idempotence and dirty generation checks. No storage or actuator calls.\n";
}
int main(){testAudit();testEdit();}
