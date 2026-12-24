#include "BrewingPreferenceApi.h"
#include "OnlineProfileService.h"
#include "FactoryProfiles.h"
#include "ProfileSlotIo.h"
#include "ShadowTransaction.h"
#include <cassert>
#include <iostream>
#include <string>
using namespace gaggia::target;
using namespace gaggia::simulation;
static MachineSettings config(){return {{1,170,-.2f,12,150000,30000,20000,20000,180000000},{60,.27f,-.2f,12},50000,120000,{12,12,100,200,180000,85,98},{93,140,11,2,3,100,2,4,true,true,900000000},{3000000,8000000,1000000,85,4},50000};}
int main(int argc,char** argv){
    assert(argc==2);auto cfg=config();ProfileLibrary bank(cfg.phaseLimits,NativeFactoryProfiles,NativeFactoryCount);assert(bank.factoryCount()==5);
    std::string a=std::string(argv[1])+"/brew-a",b=std::string(argv[1])+"/brew-b";ProfileSlotIo io(a.c_str(),b.c_str());
    BrewingPreferenceJournal journal;assert(journal.boot(io,bank,{})==JournalResult::Busy);assert(journal.boot(io,bank,{true,true,true})==JournalResult::Empty);
    BrewingPreferenceService prefs(journal);assert(prefs.boot(bank)&&prefs.value().id==ProfileLibrary::FactoryIdBase+1&&!prefs.value().prefill);
    MachineShadow machine(cfg);assert(machine.applyBasketPrefill(true,{},true));ProfileSelection selection;const auto* f=bank.find(ProfileLibrary::FactoryIdBase+2);assert(f&&selection.loadStartup(machine,*f));
    assert(machine.basketPrefillEnabled());
    // Prepend a safe phase in the same program engine; verify strict threshold
    // and timeout independently of the simulated controller's sensor filter.
    Program p{};p.count=2;p.phases[0].end=7;p.phases[0].stop.pressureAbove=.1f;p.phases[1].meta.pressureMode=true;p.phases[1].end=6;p.phases[1].stop.timeMs=1000;
    LegacyProgram legacy(cfg.phaseLimits);BrewCommand cmd{};assert(legacy.load(p,8000)&&legacy.begin(100));assert(legacy.step(100,{},cmd)==ProgramState::Running&&cmd.target==7&&!cmd.phase.pressureMode);assert(legacy.step(1000100,{.05f,0,0,0},cmd)==ProgramState::Running&&legacy.index()==0);assert(legacy.step(1100100,{.2f,0,0,0},cmd)==ProgramState::Running&&legacy.index()==1&&cmd.target==6&&cmd.phase.pressureMode);
    legacy.end();assert(legacy.load(p,8000)&&legacy.begin(100));assert(legacy.step(8000100,{},cmd)==ProgramState::Fault&&cmd.target==0);
    ShadowPump pump;LineTiming timing{};assert(timingFor(50,timing)&&pump.reset(0));uint64_t now=0;for(int i=0;i<33;++i){now+=timing.nominalUs;pump.edge(now,[](uint64_t){return true;});}uint64_t edge=now+timing.nominalUs,ctl=now,alarm=UINT64_MAX;bool held=false;float pressure=0.0f;
    auto step=[&]{now=std::min({edge,ctl,alarm});if(now==alarm){pump.expired(now);alarm=UINT64_MAX;}if(now==edge){pump.edge(now,[](uint64_t){return true;});if(pump.stats().pending)alarm=now+timing.gateUs;edge+=timing.nominalUs;}if(now==ctl){MachineInput input{{93,now,true},{pressure,now,true},held?Selection::Brew:Selection::None,held};ShadowTransaction tx(now,pump.stats());machine.tick(now,input,tx);assert(tx.commit(now,20000,pump));ctl+=5000;}};
    for(int i=0;i<2000&&machine.view().mode!=MachineMode::Idle;++i){step();}assert(machine.view().mode==MachineMode::Idle);
    BrewingPrefs want{f->id,f->revision,1};assert(!prefs.submit(bank,0,bank.generation(),want,now));assert(prefs.submit(bank,prefs.revision(),bank.generation(),want,now));prefs.consume(machine,{},now);prefs.poll();assert(prefs.value()==want&&prefs.revision()==2&&!prefs.durable());
    MaintenanceStoragePermit permit{true,true,true,{}};permit.view.mode=MachineMode::Storage;assert(journal.commit(io,want,bank,{})==JournalResult::Busy);assert(journal.commit(io,want,bank,permit)==JournalResult::Ok&&prefs.durable());BrewingPreferenceJournal restored;assert(restored.boot(io,bank,{true,true,true})==JournalResult::Ok&&restored.value()==want);
    // Machine started with a 60 Hz normalized pump coefficient, on a detected
    // 50 Hz line; real native profile/estimator should now remain operational.
    held=true;auto until=now+500000;while(now<until)step();assert(machine.view().mode==MachineMode::Brew&&machine.phase()==0&&machine.view().grant.allowed);pressure=.5f;until=now+500000;while(now<until)step();assert(machine.view().mode==MachineMode::Brew&&machine.phase()>=1);held=false;until=now+200000;while(now<until)step();assert(machine.view().mode==MachineMode::Idle&&!machine.view().grant.demand.pump);
    // A startup profile is pinned to an exact revision. Editing it must not
    // poison an otherwise valid journal save, and fallback cannot change the
    // current extraction or controller-owned prefill setting.
    uint32_t userId=0;assert(bank.create(bank.generation(),f->name,f->program,userId)==ProfileResult::Ok);
    BrewingPrefs user{userId,1,1};assert(prefs.submit(bank,prefs.revision(),bank.generation(),user,now));prefs.consume(machine,{},now);prefs.poll();assert(prefs.reconcile(bank)&&prefs.value()==user);
    assert(journal.commit(io,prefs.value(),bank,permit)==JournalResult::Ok);
    assert(bank.replace(bank.generation(),userId,1,f->name,f->program)==ProfileResult::Ok);
    const auto beforeFallback=prefs.revision();assert(prefs.reconcile(bank)&&prefs.fallback()&&prefs.revision()==beforeFallback+1);
    assert(prefs.value().id==ProfileLibrary::FactoryIdBase+1&&prefs.value().prefill==1&&machine.basketPrefillEnabled()&&!prefs.durable());
    assert(prefs.reconcile(bank)&&prefs.revision()==beforeFallback+1);
    assert(journal.commit(io,prefs.value(),bank,permit)==JournalResult::Ok&&prefs.durable());
    BrewingPreferenceJournal fallbackRestored;assert(fallbackRestored.boot(io,bank,{true,true,true})==JournalResult::Ok&&fallbackRestored.value()==prefs.value());
    // Simulate power loss between a profile deletion and preference commit.
    user.recipeRevision=2;assert(journal.commit(io,user,bank,permit)==JournalResult::Ok);
    assert(bank.erase(bank.generation(),userId,2)==ProfileResult::Ok);
    BrewingPreferenceJournal interrupted;assert(interrupted.boot(io,bank,{true,true,true})==JournalResult::Ok);
    BrewingPreferenceService recovered(interrupted);assert(recovered.boot(bank)&&recovered.fallback()&&recovered.revision()>1&&!recovered.durable());
    assert(recovered.reconcile(bank)&&interrupted.commit(io,recovered.value(),bank,permit)==JournalResult::Ok&&recovered.durable());
    // Same-core service and worker handoff. No actual network or certificates.
    OnlineProfileService online;online.workerAvailable(true);StationLink link{1,2};online.poll(1,link,true,true);assert(online.refresh(2));OnlineProfileService::Request req;assert(online.takeWork(req)&&req.catalog);auto& reply=online.workerReply();reply.catalog->count=1;assert(reply.catalog->rows[0].name.assign("test.json",9));reply.ok=true;online.finishWork();online.poll(3,link,true,true);assert(online.view()==OnlineView::Catalog&&online.open(0,4)&&online.takeWork(req)&&!req.catalog);auto& recipeReply=online.workerReply();recipeReply.recipe.name=f->name;recipeReply.recipe.program=f->program;recipeReply.ok=true;online.finishWork();online.poll(5,link,true,true);assert(online.preview()&&online.previewRevision());online.backToCatalog();assert(online.open(0,6)&&online.takeWork(req));online.poll(7,{1,3},true,true);assert(online.cancelled());online.workerReply().ok=true;online.finishWork();online.poll(8,{1,3},true,true);assert(!online.preview()&&online.catalog().count==0&&!online.busy());
    std::cout<<"PASS: startup profile and prefill admission, original pressure threshold and bounded timeout, detected 50 Hz native extraction from 60 Hz calibration, authorized journal readback/reboot, online service worker receipt and stale-link rejection. Host only.\n";
}
