#include "../isolated_web/src/TestPreferenceNvs.h"
#include "DisplayPreferenceService.h"
#include "DeviceTimeZone.h"
#include "HmiPageWire.h"
#include <cassert>
#include <iostream>
#include <string>
using namespace gaggia::target;
int main(){
    gaggia::webbench::TestDisplayNvs io;DisplayPreferenceService<decltype(io)> s(io);
    MaintenanceStoragePermit p{true,true,true,{}};p.view.mode=MachineMode::Storage;
    constexpr BootStoragePermit boot{true,true,true};assert(s.boot(boot)==JournalResult::Empty);
    char out[256]{};VerifiedAccess full{true,true,true,true,true};
    auto call=[&](ApiMethod m,std::string_view body,VerifiedAccess a){return s.handle({m,"/api/v1/display-preferences","application/octet-stream",body},a,p,out,sizeof out).status;};
    for(unsigned mask=0;mask<31;++mask){VerifiedAccess a{bool(mask&1),bool(mask&2),bool(mask&4),bool(mask&8),bool(mask&16)};assert(call(ApiMethod::Put,"0 1 0 50 10 1 1",a)==(mask&1?403:401));}
    for(auto bad:{"0 9 0 50 10 1 1","0 1 2 50 10 1 1","0 1 0 9 10 1 1","0 1 0 101 10 1 1","0 1 0 50 61 1 1","0 1 0 50 10 2 1","0 1 0 50 10 1 2","0 1 0 50 10 1 1 ","0 1 0 50 10 1","0 1 0 50  10 1 1","00 1 0 50 10 1 1"})assert(call(ApiMethod::Put,bad,full)==400);
    assert(call(ApiMethod::Get,"",full)==200&&s.revision()==0);
    assert(call(ApiMethod::Put,"0 1 0 50 10 1 1",full)==200&&s.revision()==1);
    assert(call(ApiMethod::Put,"0 0 1 80 5 0 0",full)==409);
    assert(call(ApiMethod::Put,"1 1 0 50 10 1 1",full)==200&&s.revision()==1);
    assert(call(ApiMethod::Put,"1 8 1 70 0 0 0",full)==200&&s.revision()==2);
    assert(fake_nvs::committed[0].empty()&&fake_nvs::committed[1].empty()&&fake_nvs::committed[2].size()==36&&fake_nvs::committed[3].size()==36);
    auto copy=fake_nvs::committed[3];for(size_t i=0;i<copy.size()*8;++i){fake_nvs::committed[3]=copy;fake_nvs::committed[3][i/8]^=uint8_t(1u<<(i%8));DisplayPreferenceService<decltype(io)> recovery(io);assert(recovery.boot(boot)==JournalResult::Ok&&recovery.revision()==1);}
    fake_nvs::committed[3]=copy;
    fake_nvs::failCommit=true;assert(call(ApiMethod::Put,"2 1 0 50 10 1 1",full)==503&&!s.readable());fake_nvs::failCommit=false;
    DisplayPreferenceService<decltype(io)> reboot(io);assert(reboot.boot(boot)==JournalResult::Ok&&reboot.revision()==2&&reboot.value()==(DisplayPrefsValues{8,1,70,0,0,0}));
    size_t transitions=0;for(uint32_t z=0;z<9;++z){auto table=deviceZones[z];for(size_t i=1;i<table.count;++i){int before=0,after=0;assert(deviceOffset(z,table.rows[i].utc-1,before)&&deviceOffset(z,table.rows[i].utc,after)&&before==table.rows[i-1].minutes&&after==table.rows[i].minutes);++transitions;}}
    int off=0;assert(!deviceOffset(9,1735689600,off)&&!deviceOffset(0,2145916800,off));
    using namespace gaggia::webbench;DisplayPrefsValues pacific{1,0,80,5,0,0};
    assert(std::string(deviceClockText({ClockReading::Synced,1767225600,0},pacific).data())=="16:00");
    // The same committed web preferences drive the native Nextion home and settings frames.
    LiveTelemetry live{};live.committed=true;live.captured=1000;live.tempAge=live.pressureAge=500000;live.temperature={92,1000,true};live.pressure={0,1000,true};
    const ClockReading synced{ClockReading::Synced,1767225600,0};
    auto field=[](const HmiPageWire& wire,const char* expected){assert(wire.ok);return std::string(reinterpret_cast<const char*>(wire.bytes.data()),wire.size).find(expected)!=std::string::npos;};
    assert(field(homeWire(1000,live,92,.5f,"Test",true,reboot.value(),synced,false,{}),"home.clock.txt=\"11:00 AM\""));
    assert(field(displayWire(true,reboot.value()),"display.bright.txt=\"70%\""));
    assert(reboot.stage({reboot.revision(),{1,0,60,10,1,1,0}})==JournalResult::Ok);
    assert(field(displayWire(true,reboot.value()),"display.bright.txt=\"70%\""));
    assert(reboot.flush(p)==JournalResult::Ok);
    auto frame=homeWire(1000,live,92,.5f,"Test",true,reboot.value(),synced,false,{});
    assert(field(frame,"home.clock.txt=\"16:00\"")&&field(frame,"home.temp.txt=\"197.6 F\""));
    frame=displayWire(true,reboot.value());assert(field(frame,"display.bright.txt=\"60%\"")&&field(frame,"display.sleep.txt=\"10 min\"")&&field(frame,"display.units.txt=\"F\""));
    DisplayPreferenceService<decltype(io)> saved(io);assert(saved.boot(boot)==JournalResult::Ok&&saved.value()==reboot.value());
    for(auto st:{ClockReading::Unavailable,ClockReading::Syncing,ClockReading::Holdover,ClockReading::Stale})assert(!deviceClockText({st,1767225600,0},pacific)[0]);
    assert(!deviceClockText({ClockReading::Synced,1767225600,7200},pacific)[0]);
    std::cout<<"PASS: display preferences, 31 denied access masks, revision checks, 288 corruption bits, failed commit/reboot, "<<transitions<<" timezone transitions, blank clock.\n";
}
