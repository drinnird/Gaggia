#include "PersistenceOwner.h"
#include "ProfileSlotIo.h"
#include "OperationalBoot.h"
#include "../host/legacy_hmi/HmiSelectionBridge.h"
#include "WebHeaders.h"
#include <filesystem>
#include <random>
#include <cassert>
#include <iostream>
#include <vector>
#include <string>
using namespace gaggia::target;
using R=JournalResult;
using D=DurabilityState;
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
    Io pi,si;ProfileLibrary bank(limits);ProfileJournal pj;BrewSettingsJournal sj;PersistenceOwner owner(pj,sj);auto c=config();
    for(unsigned mask=0;mask<7;++mask){auto r=owner.boot(pi,si,bank,c,{bool(mask&1),bool(mask&2),bool(mask&4)});assert(r.profiles==R::Busy&&r.settings==R::Busy);}
    assert(owner.status(bank,{}).profiles==D::Unavailable);assert(!pi.reads&&!si.reads);auto r=owner.boot(pi,si,bank,c,boot);assert(r.profiles==R::Empty&&r.settings==R::Empty);assert(owner.status(bank,{1,930}).profiles==D::NoRecord&&owner.status(bank,{1,930}).settings==D::NoRecord);add(bank);
    for(unsigned mask=0;mask<31;++mask){auto p=permit();p.localMaintenance=mask&1;p.exclusiveIo=mask&2;p.outputsOff=mask&4;p.view.mode=mask&8?MachineMode::Storage:MachineMode::Idle;p.view.grant.allowed=!(mask&16);r=owner.commit(pi,si,bank,{1,945},c,p);assert(r.profiles==R::Busy&&r.settings==R::Busy);}
    for(auto mode:{MachineMode::Startup,MachineMode::Brew,MachineMode::Steam,MachineMode::HotWater,MachineMode::ShotComplete,MachineMode::Recover,MachineMode::Critical,MachineMode::WaitRelease,MachineMode::WaitBrewRelease}){auto p=permit();p.view.mode=mode;r=owner.commit(pi,si,bank,{1,945},c,p);assert(r.profiles==R::Busy&&r.settings==R::Busy);}
    assert(!pi.writes&&!si.writes&&!pi.matchesCount&&!si.matchesCount);r=owner.commit(pi,si,bank,{1,945},c,permit());assert(r.profiles==R::Ok&&r.settings==R::Ok&&si.writes==1&&pi.writes==1);r=owner.commit(pi,si,bank,{2,945},c,permit());assert(r.profiles==R::Unchanged&&r.settings==R::Unchanged&&si.writes==1&&pi.writes==1);
    auto invalid=c;invalid.policy.maxTemperature=94;assert(sj.commit(si,{2,945},invalid,permit())==R::Corrupt);for(auto s:{BrewSettingsSnapshot{0,945},{0x100000,945},{1,849},{1,981}})assert(sj.commit(si,s,c,permit())==R::Corrupt);assert(si.writes==1);
    assert(owner.status(bank,{2,945}).profiles==D::Matches&&owner.status(bank,{2,945}).settings==D::Matches);add(bank);assert(owner.status(bank,{2,950}).profiles==D::Changed&&owner.status(bank,{2,950}).settings==D::Changed);si.cut=7;r=owner.commit(pi,si,bank,{2,950},c,permit());assert(r.profiles==R::Ok&&r.settings==R::IoError&&pj.durableGeneration()==2&&sj.durableDeciC()==945);
    assert(owner.status(bank,{2,950}).profiles==D::Matches&&owner.status(bank,{2,950}).settings==D::Uncertain);
    ProfileJournal restoredProfiles;BrewSettingsJournal restoredSettings;PersistenceOwner restored(restoredProfiles,restoredSettings);ProfileLibrary restoredBank(limits);auto restoredConfig=config();r=restored.boot(pi,si,restoredBank,restoredConfig,boot);assert(r.profiles==R::Ok&&r.settings==R::Ok&&restoredBank.generation()==2&&restoredConfig.thermal.brewTemp==94.5f);
    MachineShadow machine(restoredConfig);BrewSettingsMailbox mailbox;mailbox.consume(machine,{});assert(machine.defaultBrewTemperature()==94.5f&&mailbox.snapshot().revision==1&&mailbox.snapshot().deciC==945);assert(restoredConfig.policy.maxTemperature==c.policy.maxTemperature&&restoredConfig.thermal.steamTemp==c.thermal.steamTemp&&restoredConfig.calibration.maxPressure==c.calibration.maxPressure);
    std::cout<<"7 denied boot masks, 31 denied maintenance masks, nine non-idle machine modes, invalid settings, no-op wear avoidance, independent partial commit and boot-local revision verified.\n";
}
static void interruptions(){
    Io io;auto c=config();BrewSettingsJournal sj;assert(sj.boot(io,c,boot)==R::Empty);assert(sj.commit(io,{1,935},c,permit())==R::Ok);assert(sj.commit(io,{2,945},c,permit())==R::Ok);const auto old=io.data[1];
    for(size_t n=0;n<BrewSettingsJournal::ImageSize;++n){auto copy=io;auto cfg=config();BrewSettingsJournal writer;assert(writer.boot(copy,cfg,boot)==R::Ok);copy.cut=n;assert(writer.commit(copy,{3,960},cfg,permit())==R::IoError&&writer.sequence()==2);assert(copy.data[1]==old);BrewSettingsJournal reader;auto cfg2=config();assert(reader.boot(copy,cfg2,boot)==R::Ok&&reader.sequence()==2&&cfg2.thermal.brewTemp==94.5f);}
    for(size_t bit=0;bit<BrewSettingsJournal::ImageSize*8;++bit){auto copy=io;copy.data[1][bit/8]^=uint8_t(1u<<(bit%8));auto cfg=config();BrewSettingsJournal reader;assert(reader.boot(copy,cfg,boot)==R::Ok&&reader.sequence()==1&&cfg.thermal.brewTemp==93.5f);}
    {auto copy=io;copy.failReadback=true;assert(sj.commit(copy,{3,960},c,permit())==R::VerifyFailed&&sj.sequence()==2&&sj.durableDeciC()==945);
        assert(sj.uncertain());const auto attempts=copy.writes;assert(sj.commit(copy,{2,945},c,permit())==R::Unavailable&&copy.writes==attempts);
        // Failed acknowledgement does not prove the bytes were never written.
        // Recovery may legitimately choose the complete newer record.
        BrewSettingsJournal reader;auto cfg=config();assert(reader.boot(copy,cfg,boot)==R::Ok&&reader.sequence()==3&&cfg.thermal.brewTemp==96);}
    {auto copy=io;copy.data[0]=copy.data[1];BrewSettingsJournal reader;auto cfg=config();assert(reader.boot(copy,cfg,boot)==R::Ok&&reader.activeSlot()==0&&reader.sequence()==2);}
    {auto copy=io;BrewSettingsJournal retry;auto prior=config();assert(retry.boot(copy,prior,boot)==R::Ok);assert(retry.commit(copy,{3,960},c,permit())==R::Ok&&retry.sequence()==3);BrewSettingsJournal reader;auto cfg=config();assert(reader.boot(copy,cfg,boot)==R::Ok&&reader.sequence()==3&&cfg.thermal.brewTemp==96);}

    {auto copy=io;copy.error[0]=true;BrewSettingsJournal reader;auto cfg=config();assert(reader.boot(copy,cfg,boot)==R::IoError&&!reader.ready()&&cfg.thermal.brewTemp==93);}
    {auto copy=io;copy.data[0]={1};copy.data[1]={2};BrewSettingsJournal reader;auto cfg=config();assert(reader.boot(copy,cfg,boot)==R::Corrupt&&!reader.ready()&&cfg.thermal.brewTemp==93);}
    {auto copy=io;copy.data[0]=copy.data[1];copy.data[0][8]^=1;auto crc=ProfileLibrary::checksum(copy.data[0].data(),12);for(unsigned i=0;i<4;++i)copy.data[0][12+i]=uint8_t(crc>>(8*i));BrewSettingsJournal reader;auto cfg=config();assert(reader.boot(copy,cfg,boot)==R::Conflict&&!reader.ready()&&cfg.thermal.brewTemp==93);}
    {auto copy=io;copy.data[0]=copy.data[1];for(unsigned i=0;i<4;++i)copy.data[0][4+i]=255;auto crc=ProfileLibrary::checksum(copy.data[0].data(),12);for(unsigned i=0;i<4;++i)copy.data[0][12+i]=uint8_t(crc>>(8*i));BrewSettingsJournal reader;auto cfg=config();assert(reader.boot(copy,cfg,boot)==R::Ok&&reader.sequence()==UINT32_MAX);assert(reader.commit(copy,{1,955},cfg,permit())==R::Conflict);}
    {auto copy=io;auto cfg=config();cfg.policy.maxTemperature=93;BrewSettingsJournal reader;assert(reader.boot(copy,cfg,boot)==R::Corrupt&&cfg.thermal.brewTemp==93);}
    std::cout<<"16 interrupted settings writes, 128 single-bit corruptions, corrupt/missing distinction, uncertain acknowledgement recovery, readback failure, identical duplicate and equal-sequence conflict, sequence exhaustion, changed safety envelope passed.\n";
}
static void disk(const std::string& dir){
    auto a=dir+"/profile-a",b=dir+"/profile-b",c=dir+"/setting-a",d=dir+"/setting-b";ProfileSlotIo pi(a.c_str(),b.c_str()),si(c.c_str(),d.c_str());ProfileLibrary bank(limits);ProfileJournal pj;BrewSettingsJournal sj;PersistenceOwner owner(pj,sj);auto cfg=config();auto r=owner.boot(pi,si,bank,cfg,boot);assert(r.profiles==R::Empty&&r.settings==R::Empty);assert(owner.status(bank,{1,930}).profiles==D::NoRecord&&owner.status(bank,{1,930}).settings==D::NoRecord);add(bank);r=owner.commit(pi,si,bank,{1,945},cfg,permit());assert(r.profiles==R::Ok&&r.settings==R::Ok);add(bank);r=owner.commit(pi,si,bank,{2,950},cfg,permit());assert(r.profiles==R::Ok&&r.settings==R::Ok);assert(::truncate(d.c_str(),6)==0);ProfileLibrary rb(limits);ProfileJournal rp;BrewSettingsJournal rs;PersistenceOwner reload(rp,rs);cfg=config();r=reload.boot(pi,si,rb,cfg,boot);assert(r.profiles==R::Ok&&r.settings==R::Ok&&rb.generation()==2&&cfg.thermal.brewTemp==94.5f);std::cout<<"Real POSIX two-journal fsync/readback and independently recovered settings slot passed.\n";
}
// Host-only service composition. Real POSIX journals; synthetic session
// admission and display frames; no SDK, radio, UART, GPIO or actuator.
static OperationalStatus serviceStatus{};
static bool runtimeStatus(OperationalStatus& out){out=serviceStatus;return true;}
static bool testEntropy(void* context,uint8_t* out,size_t n){auto& rng=*static_cast<std::mt19937*>(context);for(size_t i=0;i<n;++i)out[i]=uint8_t(rng());return true;}
static void serviceIntegration(const std::string& dir){
    auto a=dir+"/integration-pa",b=dir+"/integration-pb",c=dir+"/integration-sa",d=dir+"/integration-sb";
    ProfileSlotIo pi(a.c_str(),b.c_str()),si(c.c_str(),d.c_str());
    ProfileLibrary bank(limits);ProfileJournal pj;BrewSettingsJournal sj;PersistenceOwner owner(pj,sj);auto cfg=config();
    OperationalBoot startup;unsigned enrolls=0,launches=0,cleanups=0;
    auto bootResult=startup.start(boot,[&]{return owner.boot(pi,si,bank,cfg,boot);},[&]{++enrolls;return true;},[&]{++launches;return true;},[&]{++cleanups;});
    assert(bootResult==OperationalBootResult::Started&&enrolls==1&&launches==1&&!cleanups);
    ProfileSelection selection;ProfileApi profile(bank,selection,limits,{100,1000000});
    MonitorApi monitor({nullptr,nullptr,nullptr,nullptr,runtimeStatus});
    WebSessions sessions({"gaggia.local","https://gaggia.local",100000000,200000000,1000000,100});
    AuthenticatedProfileApi auth(sessions,profile,&monitor);HeaderAuthenticatedProfileApi headers(auth);
    std::mt19937 entropy(81);WebCredentials creds{};assert(sessions.issueAfterAuthentication(1,true,testEntropy,&entropy,creds));
    const std::string bearer="Bearer "+std::string(creds.session.view());
    std::array<WebHeader,5> h{{{"Host","gaggia.local"},{"Authorization",bearer},{"Origin","https://gaggia.local"},{"X-CSRF-Token",creds.csrf.view()},{"Content-Type","application/json"}}};
    uint64_t now=10;std::array<char,16384> reply{};
    auto call=[&](ApiMethod method,std::string_view path,std::string_view body={}){return headers.handle(true,h.data(),h.size(),method,path,body,now++,reply.data(),reply.size());};
    auto status=[&](BrewSettingsSnapshot settings,DurabilityState p,DurabilityState s){
        serviceStatus.storage=owner.status(bank,settings);
        assert(serviceStatus.storage.profiles==p&&serviceStatus.storage.settings==s);
        const auto r=call(ApiMethod::Get,"/api/v1/runtime");assert(r.status==200);
        const std::string response(reply.data(),r.length);
        assert(response.find("\"profile_storage\":"+std::to_string(unsigned(p)))!=std::string::npos);
        assert(response.find("\"settings_storage\":"+std::to_string(unsigned(s)))!=std::string::npos);
        assert(response.find("\"physical_authority\":false")!=std::string::npos);
    };
    status({1,930},D::NoRecord,D::NoRecord);
    NativeRecipe recipe{};assert(recipe.name.assign("Integration",11));recipe.program.count=1;recipe.program.temperatureC=93;recipe.program.phases[0].end=2;recipe.program.phases[0].stop.timeMs=30000;
    std::array<char,16384> body{};size_t size=0;assert(NativeProfileJson::encode(recipe,limits,body.data(),body.size(),size)==NativeJsonResult::Ok);
    assert(call(ApiMethod::Post,"/api/v1/profiles/0",{body.data(),size}).status==201);
    assert(call(ApiMethod::Put,"/api/v1/favorites/1/0/1").status==200);
    assert(bank.generation()==2&&bank.favorite(0)==1);
    auto denied=permit();denied.exclusiveIo=false;
    auto r=owner.commit(pi,si,bank,{1,930},cfg,denied);assert(r.profiles==R::Busy&&r.settings==R::Busy);
    assert(!std::filesystem::exists(a)&&!std::filesystem::exists(c));
    r=owner.commit(pi,si,bank,{1,930},cfg,permit());assert(r.profiles==R::Ok&&r.settings==R::Ok);
    status({1,930},D::Matches,D::Matches);
    HmiSelectionBridge bridge;HmiFavoriteQuery query;FavoriteIntent intent{};HmiSelectionStatus result{};
    bridge.poll(now,profile,bank.generation());auto send=[](const uint8_t*,size_t n){return n;};
    assert(query.trigger(now,bridge.generation(),7,now,HmiAction::ProfileTemperature));assert(query.send(++now,send));assert(!query.number(++now,1,intent));assert(query.send(++now,send));assert(query.number(++now,95,intent));
    intent.context=11;assert(bridge.submit(intent));bridge.poll(now,profile,bank.generation());assert(bridge.take(result)&&result.admission==ProfileResult::Ok&&hmiCurrentContext(result,11,7));
    assert(bank.generation()==3&&bank.find(1)->program.temperatureC==95);
    assert(call(ApiMethod::Get,"/api/v1/profiles/2/1/1").status==409);
    assert(call(ApiMethod::Get,"/api/v1/profiles/3/1/2").status==200);
    assert(call(ApiMethod::Put,"/api/v1/profiles/2/1/1",{body.data(),size}).status==409);
    status({2,945},D::Changed,D::Changed);
    // The legacy Save Profile trigger reads the journal status without writing.
    FavoriteIntent save{bank.generation(),0,now,HmiAction::SaveStatus};save.page=0;save.context=12;
    assert(bridge.submit(save));bridge.poll(now,profile,bank.generation(),owner.status(bank,{2,945}));
    assert(bridge.take(result)&&result.admission==ProfileResult::Ok&&result.storage==D::Changed&&hmiCurrentContext(result,12,0));
    assert(!std::filesystem::exists(b)&&!std::filesystem::exists(d)&&bank.generation()==3);
    // Denied local commit and unimplemented remote save must not touch files.
    assert(call(ApiMethod::Post,"/api/v1/save").status==404);
    r=owner.commit(pi,si,bank,{2,945},cfg,denied);assert(r.profiles==R::Busy&&r.settings==R::Busy&&!std::filesystem::exists(b)&&!std::filesystem::exists(d));
    // A reboot before authorized save restores old records, not RAM edits.
    {ProfileLibrary old(limits);ProfileJournal p;BrewSettingsJournal s;PersistenceOwner restore(p,s);auto cc=config();auto recovered=restore.boot(pi,si,old,cc,boot);assert(recovered.profiles==R::Ok&&recovered.settings==R::Ok&&old.generation()==2&&old.find(1)->program.temperatureC==93&&cc.thermal.brewTemp==93);}
    r=owner.commit(pi,si,bank,{2,945},cfg,permit());assert(r.profiles==R::Ok&&r.settings==R::Ok);
    status({2,945},D::Matches,D::Matches);
    assert(bridge.submit(save));bridge.poll(now,profile,bank.generation(),owner.status(bank,{2,945}));
    assert(bridge.take(result)&&result.storage==D::Matches&&result.admission==ProfileResult::Ok);
    {ProfileLibrary restored(limits);ProfileJournal p;BrewSettingsJournal s;PersistenceOwner restore(p,s);auto cc=config();auto recovered=restore.boot(pi,si,restored,cc,boot);assert(recovered.profiles==R::Ok&&recovered.settings==R::Ok&&restored.generation()==3&&restored.favorite(0)==1&&restored.find(1)->revision==2&&restored.find(1)->program.temperatureC==95&&cc.thermal.brewTemp==94.5f);}
    sessions.revokeAll();assert(call(ApiMethod::Get,"/api/v1/runtime").status==401);
    std::cout<<"Host service integration: boot ordering, authenticated web create/favorite, Nextion temperature edit, stale web revision rejection, denied local/remote save, dirty status, old-record reboot, explicit save, new-record reboot and session revocation passed. No physical authority.\n";
}
int main(int argc,char** argv){assert(argc==2);guards();interruptions();disk(argv[1]);serviceIntegration(argv[1]);}

