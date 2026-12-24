#include "temporary_native_draft.h"
#include <cassert>
#include <iostream>
#include <string>
using namespace gaggia::target;
using namespace gaggia::profile_research;
constexpr PhaseLimits limits{12,12,100,200,180000,85,98};
int main(){
    // Schema fixtures only, not qualified recipes. Native v2 override retained.
    const std::string a=R"({"format":"gaggia-native-v2","name":"Synthetic draft","stop":[10000,-1,-1],"phases":[{"predictive":[false,false,false,false,0,0,0],"target":[-1,2,4,4,0],"stop":[5000,-1,-1,-1,-1,-1,-1]}],"temperature_c":93,"phase_temperatures_c":[92]})";
    std::string b=a;b.replace(b.find("[-1,2,4"),7,"[-1,3,4");
    TemporaryNativeDraft draft(limits);ProfileLibrary bank(limits);NativeRecipe s{};
    uint32_t id=99;assert(!draft.present()&&draft.revision()==0);
    assert(draft.copyToLibrary(0,bank,0,id)==ProfileResult::Missing&&id==0);
    assert(draft.replace(0,a.data(),a.size())==ProfileResult::Ok&&draft.revision()==1&&draft.present());
    assert(bank.count()==0&&bank.generation()==0);
    assert(draft.snapshot(1,s)==ProfileResult::Ok&&s.program.temperatureC==93&&s.program.phases[0].temperatureC==92&&s.program.phases[0].end==2);
    auto held=s;
    assert(draft.replace(0,b.data(),b.size())==ProfileResult::Conflict);
    assert(draft.replace(1,"{}",2)==ProfileResult::Invalid&&draft.revision()==1);
    for(size_t n=0;n<a.size();++n)assert(draft.replace(1,a.data(),n)==ProfileResult::Invalid);
    assert(draft.replace(1,b.data(),b.size())==ProfileResult::Ok&&draft.revision()==2);
    assert(held.program.phases[0].end==2&&draft.snapshot(2,s)==ProfileResult::Ok&&s.program.phases[0].end==3);
    assert(draft.copyToLibrary(1,bank,0,id)==ProfileResult::Conflict&&id==0);
    assert(draft.copyToLibrary(2,bank,9,id)==ProfileResult::Conflict&&id==0);
    assert(draft.copyToLibrary(2,bank,0,id)==ProfileResult::Ok&&id&&bank.count()==1&&bank.find(id)->program.phases[0].temperatureC==92);
    assert(draft.discard(1)==ProfileResult::Conflict&&draft.present());
    assert(draft.discard(2)==ProfileResult::Ok&&!draft.present()&&draft.revision()==3);
    assert(draft.snapshot(3,s)==ProfileResult::Missing&&bank.count()==1);
    TemporaryNativeDraft reboot(limits);assert(!reboot.present()&&reboot.revision()==0);
    assert(reboot.replace(0,a.data(),a.size())==ProfileResult::Ok);
    for(size_t i=1;i<ProfileLibrary::Capacity;++i)assert(reboot.copyToLibrary(1,bank,bank.generation(),id)==ProfileResult::Ok);
    assert(reboot.copyToLibrary(1,bank,bank.generation(),id)==ProfileResult::Full&&id==0&&reboot.present());
    assert(reboot.snapshot(1,s)==ProfileResult::Ok&&s.program.phases[0].end==2);
    PhaseLimits tighter=limits;tighter.temperatureMax=91;TemporaryNativeDraft restricted(tighter);
    assert(restricted.replace(0,a.data(),a.size())==ProfileResult::Invalid&&!restricted.present());
    std::cout<<"PASS: bounded native temporary draft ("<<sizeof(TemporaryNativeDraft)<<" host bytes), "<<a.size()<<" truncated input checks, revision conflicts, immutable snapshots, temperature retention, explicit library copy, discard, simulated reboot and full-library recovery. No target wiring or journal commit.\n";
}
