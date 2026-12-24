#include "../isolated_web/src/TestPreferenceNvs.h"
#include "StopPreferenceService.h"
#include <cassert>
#include <iostream>
using namespace gaggia::target;
int main(){gaggia::webbench::TestPreferenceNvs io;StopPreferenceService<decltype(io)> s(io);constexpr StopPreferenceLimits limits{200,200,120};constexpr BootStoragePermit boot{true,true,true};MaintenanceStoragePermit p{true,true,true,{}};p.view.mode=MachineMode::Storage;
assert(s.boot(limits,{},boot)==JournalResult::Empty);assert(s.edit({0,75,StopPreferenceEdit::Volume},p)==JournalResult::Ok);assert(s.edit({1,44,StopPreferenceEdit::Time},p)==JournalResult::Ok);assert(fake_nvs::committed[0].size()==24&&fake_nvs::committed[1].size()==24);
fake_nvs::failCommit=true;assert(s.edit({2,50,StopPreferenceEdit::Weight},p)==JournalResult::IoError&&!s.readable());fake_nvs::failCommit=false;
StopPreferenceService<decltype(io)> reboot(io);assert(reboot.boot(limits,{},boot)==JournalResult::Ok&&reboot.revision()==2&&reboot.value()==(StopPreferences{40,75,44}));
fake_nvs::failRead=true;StopPreferenceService<decltype(io)> error(io);assert(error.boot(limits,{},boot)==JournalResult::IoError&&!error.readable());fake_nvs::failRead=false;
size_t n=0;uint8_t b[24]{};assert(io.read(2,b,sizeof b,n)==SlotRead::IoError&&!io.write(2,b,sizeof b));assert(!io.write(0,b,23));fake_nvs::committed[0].resize(25);assert(io.read(0,b,sizeof b,n)==SlotRead::Invalid);
std::cout<<"NVS adapter against host fake: separate keys, reboot, failed commit, read failure and invalid slot/length passed. Not SDK or physical flash evidence.\n";}
