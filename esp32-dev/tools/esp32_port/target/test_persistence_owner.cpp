#include "PersistenceOwner.h"
#include "ProfileSlotIo.h"
#include <cassert>
#include <iostream>
#include <vector>
#include <string>
using namespace gaggia::target;
using R=JournalResult;
constexpr PhaseLimits limits{12,12,100,200,180000,85,98};
static MachineSettings config(){return {{1,170,-.2f,12,150000,30000,20000,20000,180000000},{60,.27f,-.2f,12},50000,120000,limits,{93,140,11,2,3,100,2,4,true,true,900000000},{3000000,8000000,1000000,85,4},50000};}
static BootStoragePermit boot{true,true,true};
static MaintenanceStoragePermit permit(){MaintenanceStoragePermit p{true,true,true,{}};p.view.mode=MachineMode::Storage;return p;}
struct Io {
    std::vector<uint8_t> data[2];bool present[2]{},error[2]{},failReadback=false;size_t cut=SIZE_MAX;unsigned reads=0,writes=0,matchesCount=0;
    SlotRead read(int n,uint8_t* out,size_t cap,size_t& size){++reads;size=0;if(error[n])return SlotRead::IoError;if(!present[n])return SlotRead::Missing;if(data[n].size()>cap)return SlotRead::Invalid;size=data[n].size();if(size)std::memcpy(out,data[n].data(),size);return SlotRead::Ok;}
    SlotMatch matches(int n,const uint8_t* b,size_t size){++matchesCount;if(error[n])return SlotMatch::IoError;if(failReadback)return SlotMatch::Different;return present[n]&&data[n].size()==size&&!std::memcmp(b,data[n].data(),size)?SlotMatch::Equal:SlotMatch::Different;}
    bool write(int n,const uint8_t* b,size_t size){++writes;present[n]=true;data[n].assign(b,b+std::min(size,cut));return cut>=size;}
};
static void add(ProfileLibrary& b){ProfileName name;assert(name.assign("Espresso",8));Program p{};p.count=1;p.phases[0].end=2;p.phases[0].stop.timeMs=30000;uint32_t id=0;assert(b.create(b.generation(),name,p,id)==ProfileResult::Ok);}
static void guards(){
    Io pi,si;ProfileLibrary bank(limits);ProfileJournal pj(limits);BrewSettingsJournal sj;PersistenceOwner owner(pj,sj);auto c=config();
    for(unsigned mask=0;mask<7;++mask){auto r=owner.boot(pi,si,bank,c,{bool(mask&1),bool(mask&2),bool(mask&4)});assert(r.profiles==R::Busy&&r.settings==R::Busy);}
    assert(!pi.reads&&!si.reads);auto r=owner.boot(pi,si,bank,c,boot);assert(r.profiles==R::Empty&&r.settings==R::Empty);add(bank);
    for(unsigned mask=0;mask<31;++mask){auto p=permit();p.localMaintenance=mask&1;p.exclusiveIo=mask&2;p.outputsOff=mask&4;p.view.mode=mask&8?MachineMode::Storage:MachineMode::Idle;p.view.grant.allowed=!(mask&16);r=owner.commit(pi,si,bank,{1,945},c,p);assert(r.profiles==R::Busy&&r.settings==R::Busy);}
    for(auto mode:{MachineMode::Startup,MachineMode::Brew,MachineMode::Steam,MachineMode::HotWater,MachineMode::ShotComplete,MachineMode::Recover,MachineMode::Critical,MachineMode::WaitRelease,MachineMode::WaitBrewRelease}){auto p=permit();p.view.mode=mode;r=owner.commit(pi,si,bank,{1,945},c,p);assert(r.profiles==R::Busy&&r.settings==R::Busy);}
    assert(!pi.writes&&!si.writes&&!pi.matchesCount&&!si.matchesCount);r=owner.commit(pi,si,bank,{1,945},c,permit());assert(r.profiles==R::Ok&&r.settings==R::Ok&&si.writes==1&&pi.writes==1);r=owner.commit(pi,si,bank,{2,945},c,permit());assert(r.profiles==R::Unchanged&&r.settings==R::Unchanged&&si.writes==1&&pi.writes==1);
    auto invalid=c;invalid.policy.maxTemperature=94;assert(sj.commit(si,{2,945},invalid,permit())==R::Corrupt);for(auto s:{BrewSettingsSnapshot{0,945},{0x100000,945},{1,849},{1,981}})assert(sj.commit(si,s,c,permit())==R::Corrupt);assert(si.writes==1);
    add(bank);si.cut=7;r=owner.commit(pi,si,bank,{2,950},c,permit());assert(r.profiles==R::Ok&&r.settings==R::IoError&&pj.durableGeneration()==2&&sj.durableDeciC()==945);
    ProfileJournal restoredProfiles(limits);BrewSettingsJournal restoredSettings;PersistenceOwner restored(restoredProfiles,restoredSettings);ProfileLibrary restoredBank(limits);auto restoredConfig=config();r=restored.boot(pi,si,restoredBank,restoredConfig,boot);assert(r.profiles==R::Ok&&r.settings==R::Ok&&restoredBank.generation()==2&&restoredConfig.thermal.brewTemp==94.5f);
    MachineShadow machine(restoredConfig);BrewSettingsMailbox mailbox;mailbox.consume(machine,{});assert(machine.defaultBrewTemperature()==94.5f&&mailbox.snapshot().revision==1&&mailbox.snapshot().deciC==945);assert(restoredConfig.policy.maxTemperature==c.policy.maxTemperature&&restoredConfig.thermal.steamTemp==c.thermal.steamTemp&&restoredConfig.calibration.maxPressure==c.calibration.maxPressure);
    std::cout<<"7 denied boot masks, 31 denied maintenance masks, nine non-idle machine modes, invalid settings, no-op wear avoidance, independent partial commit and boot-local revision verified.\n";
}
static void interruptions(){
    Io io;auto c=config();BrewSettingsJournal sj;assert(sj.boot(io,c,boot)==R::Empty);assert(sj.commit(io,{1,935},c,permit())==R::Ok);assert(sj.commit(io,{2,945},c,permit())==R::Ok);const auto old=io.data[1];
    for(size_t n=0;n<BrewSettingsJournal::ImageSize;++n){auto copy=io;auto cfg=config();BrewSettingsJournal writer;assert(writer.boot(copy,cfg,boot)==R::Ok);copy.cut=n;assert(writer.commit(copy,{3,960},cfg,permit())==R::IoError&&writer.sequence()==2);assert(copy.data[1]==old);BrewSettingsJournal reader;auto cfg2=config();assert(reader.boot(copy,cfg2,boot)==R::Ok&&reader.sequence()==2&&cfg2.thermal.brewTemp==94.5f);}
    for(size_t bit=0;bit<BrewSettingsJournal::ImageSize*8;++bit){auto copy=io;copy.data[1][bit/8]^=uint8_t(1u<<(bit%8));auto cfg=config();BrewSettingsJournal reader;assert(reader.boot(copy,cfg,boot)==R::Ok&&reader.sequence()==1&&cfg.thermal.brewTemp==93.5f);}
    {auto copy=io;copy.failReadback=true;assert(sj.commit(copy,{3,960},c,permit())==R::VerifyFailed&&sj.sequence()==2&&sj.durableDeciC()==945);
        // Failed acknowledgement does not prove the bytes were never written.
        // Recovery may legitimately choose the complete newer record.
        BrewSettingsJournal reader;auto cfg=config();assert(reader.boot(copy,cfg,boot)==R::Ok&&reader.sequence()==3&&cfg.thermal.brewTemp==96);}
    {auto copy=io;copy.data[0]=copy.data[1];BrewSettingsJournal reader;auto cfg=config();assert(reader.boot(copy,cfg,boot)==R::Ok&&reader.activeSlot()==0&&reader.sequence()==2);}
    {auto copy=io;assert(sj.commit(copy,{3,960},c,permit())==R::Ok&&sj.sequence()==3);BrewSettingsJournal reader;auto cfg=config();assert(reader.boot(copy,cfg,boot)==R::Ok&&reader.sequence()==3&&cfg.thermal.brewTemp==96);}

    {auto copy=io;copy.error[0]=true;BrewSettingsJournal reader;auto cfg=config();assert(reader.boot(copy,cfg,boot)==R::IoError&&!reader.ready()&&cfg.thermal.brewTemp==93);}
    {auto copy=io;copy.data[0]={1};copy.data[1]={2};BrewSettingsJournal reader;auto cfg=config();assert(reader.boot(copy,cfg,boot)==R::Corrupt&&!reader.ready()&&cfg.thermal.brewTemp==93);}
    {auto copy=io;copy.data[0]=copy.data[1];copy.data[0][8]^=1;auto crc=ProfileLibrary::checksum(copy.data[0].data(),12);for(unsigned i=0;i<4;++i)copy.data[0][12+i]=uint8_t(crc>>(8*i));BrewSettingsJournal reader;auto cfg=config();assert(reader.boot(copy,cfg,boot)==R::Conflict&&!reader.ready()&&cfg.thermal.brewTemp==93);}
    {auto copy=io;copy.data[0]=copy.data[1];for(unsigned i=0;i<4;++i)copy.data[0][4+i]=255;auto crc=ProfileLibrary::checksum(copy.data[0].data(),12);for(unsigned i=0;i<4;++i)copy.data[0][12+i]=uint8_t(crc>>(8*i));BrewSettingsJournal reader;auto cfg=config();assert(reader.boot(copy,cfg,boot)==R::Ok&&reader.sequence()==UINT32_MAX);assert(reader.commit(copy,{1,955},cfg,permit())==R::Conflict);}
    {auto copy=io;auto cfg=config();cfg.policy.maxTemperature=93;BrewSettingsJournal reader;assert(reader.boot(copy,cfg,boot)==R::Corrupt&&cfg.thermal.brewTemp==93);}
    std::cout<<"16 interrupted settings writes, 128 single-bit corruptions, corrupt/missing distinction, uncertain acknowledgement recovery, readback failure, identical duplicate and equal-sequence conflict, sequence exhaustion, changed safety envelope passed.\n";
}
static void disk(const std::string& dir){
    auto a=dir+"/profile-a",b=dir+"/profile-b",c=dir+"/setting-a",d=dir+"/setting-b";ProfileSlotIo pi(a.c_str(),b.c_str()),si(c.c_str(),d.c_str());ProfileLibrary bank(limits);ProfileJournal pj(limits);BrewSettingsJournal sj;PersistenceOwner owner(pj,sj);auto cfg=config();auto r=owner.boot(pi,si,bank,cfg,boot);assert(r.profiles==R::Empty&&r.settings==R::Empty);add(bank);r=owner.commit(pi,si,bank,{1,945},cfg,permit());assert(r.profiles==R::Ok&&r.settings==R::Ok);add(bank);r=owner.commit(pi,si,bank,{2,950},cfg,permit());assert(r.profiles==R::Ok&&r.settings==R::Ok);assert(::truncate(d.c_str(),6)==0);ProfileLibrary rb(limits);ProfileJournal rp(limits);BrewSettingsJournal rs;PersistenceOwner reload(rp,rs);cfg=config();r=reload.boot(pi,si,rb,cfg,boot);assert(r.profiles==R::Ok&&r.settings==R::Ok&&rb.generation()==2&&cfg.thermal.brewTemp==94.5f);std::cout<<"Real POSIX two-journal fsync/readback and independently recovered settings slot passed.\n";
}
int main(int argc,char** argv){assert(argc==2);guards();interruptions();disk(argv[1]);}
