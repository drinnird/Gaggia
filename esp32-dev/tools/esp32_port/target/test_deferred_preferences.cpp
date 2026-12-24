#include "DisplayPreferenceService.h"
#include "ProfileSlotIo.h"
#include <cassert>
#include <iostream>
#include <string>
using namespace gaggia::target;
int main(int argc,char** argv){
    assert(argc==2);std::string root=argv[1],a=root+"/st-a",b=root+"/st-b",c=root+"/dp-a",d=root+"/dp-b";
    ProfileSlotIo stopIo(a.c_str(),b.c_str()),displayIo(c.c_str(),d.c_str());
    StopPreferenceService<ProfileSlotIo> stop(stopIo);DisplayPreferenceService<ProfileSlotIo> display(displayIo);
    constexpr BootStoragePermit boot{true,true,true};assert(stop.boot({200,200,120},{},boot)==JournalResult::Empty);assert(display.boot(boot)==JournalResult::Empty);
    MaintenanceStoragePermit permit{true,true,true,{}};permit.view.mode=MachineMode::Storage;
    char out[256]{};VerifiedAccess full{true,true,true,true,true};
    auto put=[&](std::string_view body){return stop.handle({ApiMethod::Put,"/api/v1/stop-preferences","application/octet-stream",body},full,{},out,sizeof out,true).status;};
    assert(put("0 volume 61")==202&&stop.pending()&&stop.revision()==0&&stop.value().volumeMl==60&&std::string(out).find("\"pending\":true")!=std::string::npos);
    assert(put("0 volume 62")==409&&stop.flush({})==JournalResult::Busy&&stop.pending());
    auto v=display.value();v.brightness=50;assert(display.stage({0,v})==JournalResult::Ok&&display.pending()&&display.value().brightness==80);
    assert(display.stage({0,v})==JournalResult::Busy&&display.flush({})==JournalResult::Busy);
    assert(stop.flush(permit)==JournalResult::Ok&&display.flush(permit)==JournalResult::Ok&&!stop.pending()&&!display.pending());
    assert(stop.revision()==1&&display.revision()==1&&stop.value().volumeMl==61&&display.value().brightness==50);
    assert(put("1 volume 61")==200&&!stop.pending());assert(put("0 volume 65")==409&&put("1 time 121")==400);
    assert(put("1 time 45")==202);stop.cancelPending();assert(!stop.pending()&&stop.lastSave()==JournalResult::Unavailable&&stop.value().seconds==30);
    assert(stop.handle({ApiMethod::Get,"/api/v1/stop-preferences",{},{}},full,{},out,sizeof out,true).status==200&&std::string(out).find("\"save_failed\":true")!=std::string::npos);
    StopPreferenceService<ProfileSlotIo> sb(stopIo);DisplayPreferenceService<ProfileSlotIo> db(displayIo);
    assert(sb.boot({200,200,120},{},boot)==JournalResult::Ok&&sb.value().volumeMl==61&&sb.value().seconds==30);
    assert(db.boot(boot)==JournalResult::Ok&&db.value().brightness==50&&db.value().shotTimer==1);
    auto timerEdit=[&](std::string_view body){return db.handle({ApiMethod::Put,"/api/v1/display-preferences","application/octet-stream",body},full,{},out,sizeof out,true,true).status;};
    assert(timerEdit("1 0 1 50 5 0 0 0")==202&&db.value().shotTimer==1);
    assert(db.flush(permit)==JournalResult::Ok&&db.value().shotTimer==0);
    DisplayPreferenceService<ProfileSlotIo> reloaded(displayIo);assert(reloaded.boot(boot)==JournalResult::Ok&&reloaded.value().shotTimer==0);
    assert(reloaded.handle({ApiMethod::Get,"/api/v1/display-preferences",{},{}},full,{},out,sizeof out,true,true).status==200&&std::string(out).find("\"shot_timer\":0")!=std::string::npos);
    std::cout<<"PASS: deferred web and local display/stop requests, stale edit rejection, no write without maintenance permit, cancellation, verified commit, reboot recovery.\n";
}
