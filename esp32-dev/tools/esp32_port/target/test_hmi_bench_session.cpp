#include "HmiBenchSession.h"
#include <cassert>
#include <iostream>
using namespace gaggia::target;
struct Prefs {StopTargetValues v{};uint32_t rev=0,writes=0;bool readable()const{return true;}uint32_t revision()const{return rev;}StopTargetValues value()const{return v;}JournalResult edit(StopPreferenceEdit e,const MaintenanceStoragePermit& p){if(!p.allowed())return JournalResult::Busy;if(e.revision!=rev)return JournalResult::Conflict;switch(e.field){case StopPreferenceEdit::Weight:v.weightG=e.value;break;case StopPreferenceEdit::Volume:v.volumeMl=e.value;break;case StopPreferenceEdit::Time:v.seconds=e.value;break;}++rev;++writes;return JournalResult::Ok;}};
struct MemorySlots {
    std::array<std::array<uint8_t,StopTargetJournal::ImageSize>,2> data{};bool present[2]{};unsigned writes=0;
    SlotRead read(int slot,uint8_t* b,size_t cap,size_t& n){n=0;if(!present[slot])return SlotRead::Missing;if(cap<data[slot].size())return SlotRead::Invalid;n=data[slot].size();std::memcpy(b,data[slot].data(),n);return SlotRead::Ok;}
    SlotMatch matches(int slot,const uint8_t* b,size_t n){return present[slot]&&n==data[slot].size()&&!std::memcmp(b,data[slot].data(),n)?SlotMatch::Equal:SlotMatch::Different;}
    bool write(int slot,const uint8_t* b,size_t n){if(n!=data[slot].size())return false;std::memcpy(data[slot].data(),b,n);present[slot]=true;++writes;return true;}
};
int main(){PhaseLimits l{12,8,100,200,180000};ProfileLibrary bank(l);ProfileSelection selection;ProfileApi api(bank,selection,l,{20,1000000});HmiLocalCatalog catalog;HmiBenchSession h;Prefs prefs;MaintenanceStoragePermit permit{true,true,true,{}};permit.view.mode=MachineMode::Storage;uint64_t now=1;constexpr StopPreferenceLimits limits{200,200,120};using R=BenchTouchResult;
 auto touch=[&](uint32_t ctx,uint8_t p,uint8_t c,uint8_t e,bool allow=true){return h.touch(++now,ctx,p,c,e,allow,catalog,api,prefs,permit).result;};
 auto tap=[&](uint8_t p,uint8_t c){auto ctx=h.context();assert(touch(ctx,p,c,1)==R::Ignored);return touch(ctx,p,c,0);};
 assert(h.openStop(now,StopPreferenceEdit::Volume,prefs,limits));auto old=h.context();assert(tap(22,4)==R::Adjusted&&h.draft()==65&&!prefs.writes);assert(tap(22,5)==R::Closed&&prefs.v.volumeMl==60&&!prefs.writes);
 assert(h.openStop(now,StopPreferenceEdit::Volume,prefs,limits));assert(touch(old,22,6,1)==R::Rejected);assert(touch(h.context(),22,6,0)==R::Rejected);assert(tap(22,4)==R::Adjusted);assert(tap(22,6)==R::Saved&&prefs.v.volumeMl==65&&prefs.writes==1);assert(touch(h.context(),22,6,0)==R::Rejected);
 assert(h.openStop(now,StopPreferenceEdit::Time,prefs,limits));++prefs.rev;assert(tap(22,6)==R::Rejected&&prefs.writes==1);
 assert(h.openStop(now,StopPreferenceEdit::Time,prefs,limits));for(int i=0;i<40;++i)assert(tap(22,4)==R::Adjusted);assert(h.draft()==120);for(int i=0;i<40;++i)assert(tap(22,1)==R::Adjusted);assert(h.draft()==1);assert(touch(h.context(),22,6,1,false)==R::Rejected&&!h.context());
 assert(h.openStop(now,StopPreferenceEdit::Time,prefs,limits));assert(touch(h.context(),22,6,1)==R::Ignored);now+=HmiBenchSession::PressLifetime;assert(touch(h.context(),22,6,0)==R::Rejected);now+=HmiBenchSession::Lifetime;assert(touch(h.context(),22,6,1)==R::Rejected&&!h.context());
 ProfileName name;assert(name.assign("Classic",7));Program program{};program.count=1;program.phases[0].end=2;program.phases[0].stop.timeMs=1000;uint32_t id=0;for(int i=0;i<4;++i)assert(bank.create(bank.generation(),name,program,id)==ProfileResult::Ok);LocalProfilePage p{};assert(catalog.open(api,3,p)==ProfileResult::Ok&&h.openLocal(now,p));assert(touch(h.context(),21,6,1)==R::Rejected);assert(bank.replace(bank.generation(),id,1,name,program)==ProfileResult::Ok);assert(tap(21,5)==R::Rejected);
 assert(catalog.open(api,3,p)==ProfileResult::Ok&&h.openLocal(now,p));assert(tap(21,5)==R::Submitted&&!h.context());
 BenchTouchInput in{};assert(parseBenchTouch("4294967295 22 6 1",in)&&in.context==UINT32_MAX);for(auto s:{"0 22 6 1","1 256 6 0","1 22 256 0","1 22 6 2","01 22 6 1","1 22 6 1 ","1 22 6","1 22 6 0 1"})assert(!parseBenchTouch(s,in));
 MemorySlots io;StopPreferenceService<MemorySlots> actual(io);assert(actual.boot(limits,{}, {true,true,true})==JournalResult::Empty);
 assert(h.openStop(now,StopPreferenceEdit::Volume,actual,limits));auto actualTap=[&](uint8_t c){auto ctx=h.context();assert(h.touch(++now,ctx,22,c,1,true,catalog,api,actual,permit).result==R::Ignored);return h.touch(++now,ctx,22,c,0,true,catalog,api,actual,permit).result;};
 assert(actualTap(4)==R::Adjusted&&io.writes==0);assert(actualTap(6)==R::Saved&&io.writes==1&&actual.value().volumeMl==65);
 StopPreferenceService<MemorySlots> reboot(io);assert(reboot.boot(limits,{}, {true,true,true})==JournalResult::Ok&&reboot.value().volumeMl==65);
 assert(h.openStop(now,StopPreferenceEdit::Volume,actual,limits));assert(actualTap(4)==R::Adjusted);assert(actual.edit({actual.revision(),80,StopPreferenceEdit::Volume},permit)==JournalResult::Ok);assert(actualTap(6)==R::Rejected&&io.writes==2&&actual.value().volumeMl==80);
 auto frame=stopEditWire(1,65);assert(frame.ok&&frame.size);std::string wire(reinterpret_cast<const char*>(frame.bytes.data()),frame.size);assert(wire.find("stopedit.target.txt=\"65 mL\"")!=wire.npos);
 std::cout<<"Bench HMI: local row submission, stale profile revision, context replay, paired touch, expiration, denied admission, bounded target adjustment, Done-only saving, actual preference journal reload and conflict rejection passed.\n";
}
