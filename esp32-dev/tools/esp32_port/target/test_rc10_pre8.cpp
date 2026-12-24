#include "StopTargetJournal.h"
#include "ProfileSlotIo.h"
#include "RinseIntent.h"
#include "HmiFavoriteInput.h"
#include "HmiTouchRoute.h"
#include "../host/lcd_preview/BrewScreenState.h"
#include <cassert>
#include <iostream>
#include <vector>
#include <string>
using namespace gaggia::target;
using R=JournalResult;
static constexpr StopPreferenceLimits limits{200,200,120};
static const BootStoragePermit boot{true,true,true};
static MaintenanceStoragePermit permit(){MaintenanceStoragePermit p{true,true,true,{}};p.view.mode=MachineMode::Storage;return p;}
struct Io {
    std::vector<uint8_t> data[2];bool present[2]{},error[2]{},failReadback=false;size_t cut=SIZE_MAX;unsigned writes=0,reads=0;
    SlotRead read(int n,uint8_t* out,size_t cap,size_t& size){++reads;size=0;if(error[n])return SlotRead::IoError;if(!present[n])return SlotRead::Missing;if(data[n].size()>cap)return SlotRead::Invalid;size=data[n].size();if(size)std::memcpy(out,data[n].data(),size);return SlotRead::Ok;}
    SlotMatch matches(int n,const uint8_t* b,size_t size){if(error[n])return SlotMatch::IoError;if(failReadback)return SlotMatch::Different;return present[n]&&data[n].size()==size&&!std::memcmp(b,data[n].data(),size)?SlotMatch::Equal:SlotMatch::Different;}
    bool write(int n,const uint8_t* b,size_t size){++writes;present[n]=true;data[n].assign(b,b+std::min(size,cut));return cut>=size;}
};
static void journal(const std::string& dir){
    Io io;StopTargetJournal j;StopPreferences defaults{},first{42,65,32},second{45,70,35},third{49,80,40};
    for(unsigned i=0;i<7;++i)assert(j.boot(io,limits,defaults,{bool(i&1),bool(i&2),bool(i&4)})==R::Busy);
    assert(!io.reads&&j.boot(io,limits,defaults,boot)==R::Empty&&j.value()==defaults);
    for(unsigned i=0;i<31;++i){auto p=permit();p.localMaintenance=i&1;p.exclusiveIo=i&2;p.outputsOff=i&4;p.view.mode=i&8?MachineMode::Storage:MachineMode::Idle;p.view.grant.allowed=!(i&16);assert(j.commit(io,0,first,p)==R::Busy);}
    assert(!io.writes&&j.commit(io,0,{0,60,30},permit())==R::Corrupt);
    assert(j.commit(io,0,first,permit())==R::Ok&&j.commit(io,0,second,permit())==R::Conflict);
    assert(j.commit(io,1,first,permit())==R::Unchanged&&io.writes==1);
    assert(j.commit(io,1,second,permit())==R::Ok&&j.sequence()==2);
    for(size_t i=0;i<StopTargetJournal::ImageSize;++i){auto copy=io;StopTargetJournal w;assert(w.boot(copy,limits,defaults,boot)==R::Ok);copy.cut=i;assert(w.commit(copy,2,third,permit())==R::IoError&&w.uncertain()&&w.value()==second);StopTargetJournal r;assert(r.boot(copy,limits,defaults,boot)==R::Ok&&r.value()==second);}
    for(size_t i=0;i<StopTargetJournal::ImageSize*8;++i){auto copy=io;copy.data[1][i/8]^=uint8_t(1u<<(i%8));StopTargetJournal r;assert(r.boot(copy,limits,defaults,boot)==R::Ok&&r.value()==first);}
    {auto copy=io;copy.failReadback=true;assert(j.commit(copy,2,third,permit())==R::VerifyFailed&&j.uncertain());assert(j.commit(copy,2,third,permit())==R::Unavailable);StopTargetJournal r;assert(r.boot(copy,limits,defaults,boot)==R::Ok&&r.value()==third);}
    {auto copy=io;copy.error[0]=true;StopTargetJournal r;assert(r.boot(copy,limits,defaults,boot)==R::IoError);}
    {auto copy=io;copy.data[0]={1};copy.data[1]={2};StopTargetJournal r;assert(r.boot(copy,limits,defaults,boot)==R::Corrupt);}
    {auto copy=io;StopTargetJournal r;assert(r.boot(copy,{200,60,120},defaults,boot)==R::Corrupt);}
    {auto copy=io;copy.data[0]=copy.data[1];copy.data[0][8]^=1;auto crc=ProfileLibrary::checksum(copy.data[0].data(),20);for(unsigned k=0;k<4;++k)copy.data[0][20+k]=uint8_t(crc>>(8*k));StopTargetJournal r;assert(r.boot(copy,limits,defaults,boot)==R::Conflict);}
    auto a=dir+"/stop-a",b=dir+"/stop-b";ProfileSlotIo disk(a.c_str(),b.c_str());StopTargetJournal durable;assert(durable.boot(disk,limits,defaults,boot)==R::Empty);
    using namespace gaggia::lcd_preview;
    BrewScreenState ui({200,200,120});assert(ui.edit(StopOn::Volume,true)&&ui.adjust(72));
    auto save=[&](StopTargets v){auto r=durable.commit(disk,durable.sequence(),{v.weightG,v.volumeMl,v.seconds},permit());return r==R::Ok||r==R::Unchanged;};
    assert(durable.sequence()==0);assert(ui.done(true,false,save)&&durable.value().volumeMl==72&&ui.armed()==StopOn::Volume);
    assert(ui.edit(StopOn::Volume,true)&&ui.adjust(80)&&ui.off(true)&&durable.value().volumeMl==72&&ui.armed()==StopOn::None);
    StopTargetJournal reload;assert(reload.boot(disk,limits,defaults,boot)==R::Ok);auto v=reload.value();BrewScreenState restored({200,200,120},{v.weightG,v.volumeMl,v.seconds});assert(restored.saved().volumeMl==72&&restored.armed()==StopOn::None);
    std::cout<<"Stop target journal: 24 interrupted writes, 192 single-bit corruptions, 38 denied permits, revision conflict, readback uncertainty, POSIX Done-only persistence, Off and boot-unarmed passed.\n";
}
static void rinse(){
    RinseIntent r;TraceSummary s{};s.id=1;s.end=ShotEnd::SwitchReleased;RinseObservation off{true,false,false,Selection::None},on{true,true,false,Selection::Brew};
    for(unsigned end=0;end<256;++end){RinseIntent x;auto t=s;t.end=static_cast<ShotEnd>(end);bool ok=x.prepare(0,1,t,off);assert(ok==(t.end==ShotEnd::SwitchReleased||t.end==ShotEnd::ProfileComplete));}
    assert(!r.prepare(0,1,s,on)&&r.prepare(0,1,s,off)&&r.state()==RinseState::Prepared);
    assert(r.observe(1,{true,true,false,Selection::None},1)==RinseState::Prepared);
    assert(r.observe(2,on,1)==RinseState::Active&&!r.home(off));
    assert(r.observe(3,off,1)==RinseState::Prepared&&r.retainedShot()==1);
    assert(r.observe(4,on,1)==RinseState::Active);assert(r.observe(5,{true,true,true,Selection::HotWater},1)==RinseState::ReleaseRequired);
    assert(r.observe(6,on,1)==RinseState::ReleaseRequired&&r.observe(7,off,1)==RinseState::Disarmed);
    assert(!r.prepare(8,1,s,off)&&r.prepare(8,2,s,off)&&r.home(off));
    assert(r.prepare(9,3,s,off));assert(r.observe(8,on,1)==RinseState::ReleaseRequired);assert(r.observe(10,off,1)==RinseState::Disarmed);
    assert(r.prepare(11,4,s,off));assert(r.observe(12,on,2)==RinseState::ReleaseRequired);
    std::cout<<"Rinse lifecycle: 256 terminal-state combinations, fresh physical switch, raw release, mode conflict, stale context, trace ID and rollback passed; no pump command.\n";
}
static void touch(){
    LegacyHmiInput decoder(true),legacy;HmiTouchRoute route;uint64_t now=0;
    auto frame=[&](uint8_t page,uint8_t id,uint8_t edge){HmiEvent result{};for(uint8_t b:{uint8_t(0x65),page,id,edge,uint8_t(255),uint8_t(255),uint8_t(255)}){auto e=decoder.byte(++now,b);assert(legacy.byte(now,b).kind==HmiKind::None);if(e.kind!=HmiKind::None)result=e;}if(result.kind!=HmiKind::Touch)return TouchIntent{};return route.event(now,uint8_t(result.value),uint8_t(result.value>>8),uint8_t(result.value>>16));};
    assert(route.confirm(22,1));assert(frame(22,6,0).action==TouchAction::None);assert(frame(22,6,1).action==TouchAction::None);assert(frame(22,6,0).action==TouchAction::Done);assert(frame(22,6,0).action==TouchAction::None);
    assert(route.confirm(21,2));frame(21,3,1);assert(frame(21,3,0).action==TouchAction::None);assert(route.confirm(21,3,true));frame(21,3,1);assert(frame(21,3,0).action==TouchAction::Refresh);
    frame(21,4,1);route.invalidate();assert(frame(21,4,0).action==TouchAction::None);assert(!route.confirm(21,3));assert(route.confirm(21,4));frame(21,4,1);now+=HmiTouchRoute::MaxPressUs;assert(frame(21,4,0).action==TouchAction::None);
    unsigned allowed=0;for(unsigned p=0;p<256;++p)for(unsigned id=0;id<256;++id)if(touchRoute(p,id)!=TouchAction::None)++allowed;assert(allowed==20);
    std::cout<<"Nextion touch contract: 65,536 page/component routes, opt-in framing, paired press/release, duplicate rejection, page context, refresh tab and expiry passed. Proposed IDs only.\n";
}
int main(int argc,char** argv){assert(argc==2);journal(argv[1]);rinse();touch();}
