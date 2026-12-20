#include "StopPreferenceService.h"
#include "ProfileSlotIo.h"
#include "LocalCatalogCommand.h"
#include "HmiClockText.h"
#include <cassert>
#include <iostream>
#include <string>
using namespace gaggia::target;
int main(int argc,char** argv){
    assert(argc==2);std::string a=std::string(argv[1])+"/stop9-a",b=std::string(argv[1])+"/stop9-b";ProfileSlotIo io(a.c_str(),b.c_str());StopPreferenceService<ProfileSlotIo> svc(io);
    assert(svc.boot({200,200,120},{},{true,true,true})==JournalResult::Empty);
    MaintenanceStoragePermit p{true,true,true,{}};p.view.mode=MachineMode::Storage;
    char out[256]{};VerifiedAccess full{true,true,true,true,true};
    auto call=[&](ApiMethod method,std::string_view body,VerifiedAccess access=VerifiedAccess{true,true,true,true,true},size_t cap=256){return svc.handle({method,"/api/v1/stop-preferences","application/octet-stream",body},access,p,out,cap).status;};
    assert(call(ApiMethod::Get,"")==200&&std::string(out).find("\"revision\":0")!=std::string::npos);
    for(unsigned mask=0;mask<31;++mask){VerifiedAccess v{bool(mask&1),bool(mask&2),bool(mask&4),bool(mask&8),bool(mask&16)};assert(call(ApiMethod::Put,"0 volume 65",v)==(mask&1?403:401));}
    for(auto s:{"0 volume 0","0 volume 201","0 volume 01","0  volume 65","0 volume 65 ","0 volume 4294967296","0 pressure 9","0 volume -1","0 volume 5\n","0 volume"})assert(call(ApiMethod::Put,s)==400);
    assert(call(ApiMethod::Put,"0 volume 65",full,10)==507&&svc.revision()==0);
    assert(call(ApiMethod::Put,"0 volume 65")==200&&svc.revision()==1&&svc.value().volumeMl==65);
    StopPreferenceEdit e{};assert(parseStopPreference("0 time 45",e)&&svc.edit(e,p)==JournalResult::Conflict);
    assert(parseStopPreference("1 time 45",e)&&svc.edit(e,p)==JournalResult::Ok);
    assert(call(ApiMethod::Put,"1 weight 42")==409&&call(ApiMethod::Put,"2 weight 42")==200);
    assert(call(ApiMethod::Put,"3 weight 42")==200&&svc.revision()==3);
    StopPreferenceService<ProfileSlotIo> reboot(io);assert(reboot.boot({200,200,120},{},{true,true,true})==JournalResult::Ok&&reboot.revision()==3&&reboot.value()==(StopPreferences{42,65,45}));
    LocalCatalogCommand c{};for(auto s:{"list 1","list 00","list -3","select 0 0","select 1 3","select 1 0 ","select 4294967296 0","receipt ","start"})assert(!parseLocalCatalogCommand(s,c));
    assert(parseLocalCatalogCommand("list 3",c)&&c.kind==LocalCatalogCommand::List&&c.index==3);assert(parseLocalCatalogCommand("select 123 2",c)&&c.kind==LocalCatalogCommand::Select&&c.token==123&&c.index==2);assert(parseLocalCatalogCommand("receipt",c)&&c.kind==LocalCatalogCommand::Receipt);
    using namespace gaggia::webbench;constexpr int64_t midnight=NetworkClock::Earliest;
    for(int m=0;m<1440;++m){ClockReading r{ClockReading::Synced,midnight+m*60,0};for(int offset:{-720,-480,0,330,840})for(bool twelve:{false,true}){int local=(m+offset+1440)%1440;char expected[16]{};int h=local/60;if(twelve)snprintf(expected,sizeof expected,"%d:%02d %s",h%12?h%12:12,local%60,h<12?"AM":"PM");else snprintf(expected,sizeof expected,"%02d:%02d",h,local%60);assert(std::string(hmiClockText(r,offset,twelve).data())==expected);}}
    for(auto state:{ClockReading::Unavailable,ClockReading::Syncing,ClockReading::Stale,ClockReading::Holdover})assert(std::string(hmiClockText({state,midnight,0},0,false).data())=="");
    assert(hmiClockText({ClockReading::Synced,midnight,0},841,true)[0]==0);
    assert(hmiClockText({ClockReading::Synced,midnight,7200},0,true)[0]==0);
    assert(hmiClockText({ClockReading::Synced,midnight,7199},0,true)[0]!=0);
    assert(hmiClockText({ClockReading::Synced,0,0},0,true)[0]==0);
    NetworkClock net; assert(!hmiClockText(net.read(0,false),0,false)[0]);assert(net.observe(0,midnight));assert(hmiClockText(net.read(1,true),0,false)[0]);net.networkLost();assert(!hmiClockText(net.read(2,false),0,false)[0]);assert(!hmiClockText(net.read(3,true),0,false)[0]);assert(net.observe(4,midnight+1));assert(hmiClockText(net.read(5,true),0,false)[0]);
    std::cout<<"RC10-pre9: shared stop preference edits, all 31 denied access masks, stale revisions, strict parsing, bounded reply, POSIX reboot, local catalog command parsing, 14400 clock format projections passed.\n";
}
