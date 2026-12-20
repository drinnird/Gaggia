#include "../isolated_web/src/NetworkClock.h"
#include <cassert>
#include <iostream>
using namespace gaggia::webbench;
int main(){
 NetworkClock c;constexpr int64_t epoch=1797638400;constexpr uint64_t t=10000000;
 assert(c.read(t,false).state==ClockReading::Unavailable);
 assert(c.read(t,true).state==ClockReading::Syncing);
 for(auto bad:{int64_t(0),int64_t(-1),NetworkClock::Earliest-1,NetworkClock::Latest})assert(!c.observe(t,bad));
 assert(c.observe(t,epoch));
 for(uint64_t seconds=0;seconds<10000;++seconds){auto v=c.read(t+seconds*1000000,true);assert(v.utc==epoch+int64_t(seconds)&&v.ageSeconds==seconds);assert(v.state==(seconds>=7200?ClockReading::Stale:ClockReading::Synced));}
 assert(c.read(t+1000000,false).state==ClockReading::Holdover);
 c.networkLost();assert(c.read(t+1000000,true).state==ClockReading::Holdover);
 assert(!c.observe(t+1000000,0));assert(c.read(t+1000000,true).state==ClockReading::Holdover);
 assert(c.observe(t+2000000,epoch+2));assert(c.read(t+2000000,true).state==ClockReading::Synced);
 assert(!c.observe(t-1,epoch));assert(c.read(t-1,false).utc==0);
 assert(c.observe(t+100000000,epoch-30));assert(c.read(t+100000000,true).utc==epoch-30);
 assert(c.observe(t+200000000,NetworkClock::Latest-1));assert(c.read(t+201000000,true).state==ClockReading::Unavailable);
 NetworkClock reboot;assert(reboot.read(t,false).utc==0);
 std::cout<<"PASS: 10000 wall-clock projections, invalid epochs, offline/reconnect holdover, invalid resync, stale sync, correction, overflow, reboot.\n";
}
