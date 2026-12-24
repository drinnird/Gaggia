#include "ThermalPreferenceApi.h"
#include "ProfileSlotIo.h"
#include "FactoryProfiles.h"
#include "ShadowTransaction.h"
#include <cassert>
#include <iostream>
#include <string>
using namespace gaggia::target;
using namespace gaggia::simulation;
static MachineSettings config(){return {{1,170,-.2f,12,150000,30000,20000,20000,180000000},{60,.27f,-.2f,12},50000,120000,{12,12,100,200,180000,85,98},{93,140,11,2,3,100,2,4,true,true,900000000},{3000000,8000000,1000000,85,4},50000};}
int main(int argc,char** argv){
    assert(argc==2);std::string a=std::string(argv[1])+"/thermal-a",b=std::string(argv[1])+"/thermal-b";ProfileSlotIo io(a.c_str(),b.c_str());
    auto c=config();ThermalPreferenceJournal journal;assert(journal.boot(io,c,{})==JournalResult::Busy);assert(journal.boot(io,c,{true,true,true})==JournalResult::Empty);
    MachineShadow m(c);ProfileLibrary bank(c.phaseLimits,NativeFactoryProfiles,NativeFactoryCount);ProfileSelection selection;const auto* p=bank.find(ProfileLibrary::FactoryIdBase+1);assert(p&&selection.loadStartup(m,*p)&&selection.selected().id==p->id&&!selection.loadStartup(m,*p));
    assert(m.applyThermalPreferences(125,false,{},true)&&!m.brewDeltaEnabled()&&m.steamTarget()==125);assert(!m.applyThermalPreferences(155,true,{},true));
    ThermalPreferenceMailbox mailbox;ThermalPreferenceApi api(mailbox,journal);mailbox.consume(m,{});char buf[256]{};const VerifiedAccess full{true,true,true,true,true};
    auto get=[&](std::string_view path){return api.handle({ApiMethod::Get,path,"",{}},full,buf,sizeof buf).status;};
    auto put=[&](std::string_view body,VerifiedAccess access={true,true,true,true,true}){return api.handle({ApiMethod::Put,"/api/v1/thermal-preferences","application/octet-stream",body},access,buf,sizeof buf).status;};
    assert(get("/api/v1/thermal-preferences")==200&&std::string(buf).find("\"steam_c\":125")!=std::string::npos);assert(put("1 155 1")==400);assert(put("1 130 1",{})==401);assert(put("1 130 1")==202);mailbox.consume(m,{});assert(get("/api/v1/thermal-preferences/receipt/1")==200&&std::string(buf).find("busy")!=std::string::npos);
    ShadowPump pump;LineTiming timing{};assert(timingFor(60,timing)&&pump.reset(0));uint64_t now=0;for(unsigned i=0;i<33;++i){now+=timing.nominalUs;pump.edge(now,[](uint64_t){return true;});}
    uint64_t edge=now+timing.nominalUs,ctl=now,alarm=UINT64_MAX;for(unsigned i=0;i<100000&&m.view().mode!=MachineMode::Idle;++i){now=std::min({edge,ctl,alarm});if(now==alarm){pump.expired(now);alarm=UINT64_MAX;}if(now==edge){pump.edge(now,[](uint64_t){return true;});if(pump.stats().pending)alarm=now+timing.gateUs;edge+=timing.nominalUs;}if(now==ctl){MachineInput in{{92,now,true},{3,now,true}};ShadowTransaction tx(now,pump.stats());m.tick(now,in,tx);assert(tx.commit(now,20000,pump));ctl+=5000;}}
    assert(m.view().mode==MachineMode::Idle);assert(put("1 130 1 16")==202);mailbox.consume(m,{});assert(get("/api/v1/thermal-preferences/receipt/2")==200&&std::string(buf).find("applied")!=std::string::npos);assert(m.steamTarget()==130&&m.brewDeltaEnabled()&&m.brewTemperatureOffset()==8);assert(put("1 132 0")==409);assert(put("2 110 1 30")==202);mailbox.consume(m,{});assert(get("/api/v1/thermal-preferences/receipt/3")==200&&std::string(buf).find("invalid")!=std::string::npos);assert(m.brewTemperatureOffset()==8);
    assert(journal.commit(io,mailbox.snapshot(),c,{})==JournalResult::Busy&&!api.durable());MaintenanceStoragePermit maintenance{true,true,true,{}};maintenance.view.mode=MachineMode::Storage;assert(journal.commit(io,mailbox.snapshot(),c,maintenance)==JournalResult::Ok&&api.durable());assert(journal.commit(io,mailbox.snapshot(),c,maintenance)==JournalResult::Unchanged);
    ThermalPreferenceJournal restore;assert(restore.boot(io,c,{true,true,true})==JournalResult::Ok);MachineShadow restarted(c);auto r=restore.value();assert(restarted.applyThermalPreferences(float(r.steamC),r.delta,{},true,r.offsetHalf*.5f)&&restarted.brewTemperatureOffset()==8&&restarted.steamTarget()==130&&restarted.brewDeltaEnabled());
    ThermalPlan heater(c.thermal);assert(heater.setUserPreferences(125,false));assert(!heater.step(1,ThermalMode::Steam,130,0,0).heat);assert(heater.step(2,ThermalMode::Steam,124,0,0).heat);assert(!heater.setUserPreferences(155,true));
    ThermalPlan on(c.thermal),off(c.thermal);assert(off.setUserPreferences(140,false));auto x=on.step(1,ThermalMode::Brew,95,1,3),y=off.step(1,ThermalMode::Brew,95,1,3);assert(x.valid&&y.valid);x=on.step(100000,ThermalMode::Brew,95,1,3);y=off.step(100000,ThermalMode::Brew,95,1,3);assert(x.heat&&!y.heat);
    std::cout<<"PASS: factory startup identity; thermal API revision/authentication/idle admission, applied receipt, protected journal refusal/readback/reboot, and actual steam/delta planner behavior. Host only.\n";
}
