#include "../isolated_web/src/SyntheticBrewRuntime.h"
#include "HmiManualSelection.h"
#include "HmiGraphWire.h"
#include "TemporaryProfileApi.h"
#include <cassert>
#include <iostream>
using namespace gaggia::webbench;
struct MemorySlots {
    std::array<std::array<uint8_t,StopTargetJournal::ImageSize>,2> data{};bool present[2]{};unsigned writes=0;
    SlotRead read(int slot,uint8_t* b,size_t cap,size_t& n){n=0;if(!present[slot])return SlotRead::Missing;if(cap<data[slot].size())return SlotRead::Invalid;n=data[slot].size();std::memcpy(b,data[slot].data(),n);return SlotRead::Ok;}
    SlotMatch matches(int slot,const uint8_t* b,size_t n){return present[slot]&&n==data[slot].size()&&!std::memcmp(b,data[slot].data(),n)?SlotMatch::Equal:SlotMatch::Different;}
    bool write(int slot,const uint8_t* b,size_t n){if(n!=data[slot].size())return false;std::memcpy(data[slot].data(),b,n);present[slot]=true;++writes;return true;}
};
struct Rig {
    MachineShadow m{config()};SyntheticBrewRuntime rt;SharedTrace<192> trace;LiveTelemetry latest{};ProfileLibrary bank{limits};ProfileSelection sel;ProfileApi api{bank,sel,limits,{20,1000000}};uint64_t wall=10000000;
    Rig(){assert(rt.boot(m));run(20);assert(m.view().mode==MachineMode::Idle);assert(!rt.setSwitch(true,m));}
    void run(unsigned n){for(unsigned i=0;i<n;++i){wall+=5000;assert(rt.step(wall,m,sel.selected(),trace,latest));}}
    void manual(bool pressure){uint32_t ticket=0;assert(submitHmiManual(api,{pressure,pressure?60u:20u,pressure?40u:90u},limits,ticket)==ProfileResult::Ok);assert(sel.consume(m,rt.input()));api.pollSelection();SelectionReceipt r{};assert(api.takeLocalReceipt(r)&&r.ticket==ticket&&r.result==SelectionResult::Applied);rt.selected();}
    TraceSummary summary(){TraceSummary s{};assert(trace.summary(s));return s;}
    void released(){assert(rt.setSwitch(false,m));run(100);assert(m.view().mode==MachineMode::Idle);}
};
int main(){
    Rig r;r.manual(true);MemorySlots io;StopPreferenceService<MemorySlots> prefs(io);HmiBenchSession h;HmiLocalCatalog catalog;MaintenanceStoragePermit permit{true,true,true,{}};permit.view.mode=MachineMode::Storage;
    assert(prefs.boot({200,200,120},{40,2,2},{true,true,true})==JournalResult::Empty);
    int arm=-1;auto tap=[&](uint8_t c){auto ctx=h.context();assert(r.rt.touch(++r.wall,{ctx,22,c,1},r.m,h,catalog,r.api,prefs,permit,arm).result==BenchTouchResult::Ignored&&arm==-1);return r.rt.touch(++r.wall,{ctx,22,c,0},r.m,h,catalog,r.api,prefs,permit,arm).result;};
    assert(h.openStop(r.wall,StopPreferenceEdit::Time,prefs,{200,200,120}));assert(tap(3)==BenchTouchResult::Adjusted&&io.writes==0&&arm==-1);assert(tap(2)==BenchTouchResult::Adjusted);assert(tap(6)==BenchTouchResult::Saved&&io.writes==1&&arm==1);assert(r.rt.setSwitch(true,r.m));r.run(100);assert(r.latest.shotRunning&&r.latest.manual&&r.summary().count>0);r.run(500);auto shot=r.summary();assert(shot.end==ShotEnd::ProfileComplete&&shot.elapsedUs>=2000000&&shot.elapsedUs<=2010000);r.run(500);assert(r.summary().id==shot.id&&!r.latest.shotRunning);r.released();
    TracePage before{},after{};assert(r.trace.page(shot.id,shot.discarded,before)==TraceRead::Ok);assert(r.rt.rinsePrepare(r.m,shot));assert(r.rt.setSwitch(true,r.m));r.run(200);assert(r.rt.rinseState()==RinseState::Active&&!r.latest.shotRunning);assert(!r.rt.rinseHome());r.released();assert(r.rt.rinseState()==RinseState::Prepared&&r.rt.rinseHome());assert(r.trace.page(shot.id,shot.discarded,after)==TraceRead::Ok);assert(after.count==before.count&&r.summary().elapsedUs==shot.elapsedUs&&r.summary().lastObserved==shot.lastObserved);
    r.manual(false);assert(h.openStop(r.wall,StopPreferenceEdit::Volume,prefs,{200,200,120}));assert(tap(6)==BenchTouchResult::Saved&&arm==1);assert(r.rt.setSwitch(true,r.m));r.run(3000);auto vol=r.summary();assert(vol.id==shot.id+1&&vol.end==ShotEnd::ProfileComplete&&vol.finalEstimateAvailable&&vol.finalWater>=2);r.released();
    Program p{};p.count=1;p.phases[0].end=2;p.phases[0].stop.timeMs=1500;ProfileName name{};assert(name.assign("Fixture",7));uint32_t id=0,ticket=0;assert(r.bank.create(r.bank.generation(),name,p,id)==ProfileResult::Ok);assert(r.api.submitLocalProfile(r.bank.generation(),id,1,ticket)==ProfileResult::Ok);assert(r.sel.consume(r.m,r.rt.input()));r.api.pollSelection();SelectionReceipt receipt{};assert(r.api.takeLocalReceipt(receipt)&&receipt.result==SelectionResult::Applied);r.rt.selected();assert(r.rt.setSwitch(true,r.m));r.run(600);auto native=r.summary();assert(native.id==vol.id+1&&native.recipeId==id&&native.recipeRevision==1&&native.end==ShotEnd::ProfileComplete);r.released();
    TemporaryProfileApi tmp(r.bank,limits,&r.api);char out[16384]{};const VerifiedAccess full{true,true,true,true,true};
    const std::string_view json=R"({"format":"gaggia-native-v2","name":"Temporary test","stop":[10000,-1,-1],"phases":[{"predictive":[false,false,false,false,0,0,0],"target":[-1,2,4,4,0],"stop":[1000,-1,-1,-1,-1,-1,-1]}],"temperature_c":93,"phase_temperatures_c":[92]})";
    auto result=tmp.handle({ApiMethod::Put,"/api/v1/draft/0","application/json",json},full,1000000,out,sizeof out);assert(result.status==200);
    assert(tmp.handle({ApiMethod::Post,"/api/v1/draft-select/1",{},{}},{true,true,false,false,false},2000000,out,sizeof out).status==403);
    assert(tmp.handle({ApiMethod::Post,"/api/v1/draft-select/1",{},{}},full,2000000,out,sizeof out).status==202);
    assert(r.sel.consume(r.m,r.rt.serviceInput()));r.api.pollSelection();r.rt.selected();assert(r.sel.selected().id==0&&r.sel.selected().revision==1&&r.bank.count()==1);
    assert(tmp.handle({ApiMethod::Delete,"/api/v1/draft/1",{},{}},full,3000000,out,sizeof out).status==200); // immutable selected copy
    assert(r.rt.setSwitch(true,r.m));r.run(400);assert(r.summary().id==native.id+1&&r.summary().end==ShotEnd::ProfileComplete&&r.m.temporaryConsumed());r.released();assert(!r.rt.setSwitch(true,r.m));
    std::cout<<"PASS integrated isolated controller: native, immutable RAM one-shot and manual selection, Done-only journal save and time/estimated-volume stops, held switch, trace retention across simulated rinse, no start on selection\n";
}
