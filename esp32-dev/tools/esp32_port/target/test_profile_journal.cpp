#include "ProfileSlotIo.h"
#include <cassert>
#include <iostream>
#include <vector>
#include <string>
using namespace gaggia::target;
constexpr PhaseLimits limits{12,12,100,200,180000};
struct FakeIo {
    std::vector<uint8_t> slots[2];bool present[2]{},error[2]{};size_t cut=SIZE_MAX;bool flip=false,failVerify=false;unsigned writes=0;
    SlotRead read(int slot,uint8_t* b,size_t cap,size_t& n){n=0;if(error[slot])return SlotRead::IoError;if(!present[slot])return SlotRead::Missing;if(slots[slot].size()>cap)return SlotRead::Invalid;n=slots[slot].size();if(n)std::memcpy(b,slots[slot].data(),n);return SlotRead::Ok;}
    SlotMatch matches(int slot,const uint8_t* p,size_t n){if(error[slot]||failVerify)return SlotMatch::IoError;return present[slot]&&slots[slot].size()==n&&!std::memcmp(slots[slot].data(),p,n)?SlotMatch::Equal:SlotMatch::Different;}
    bool write(int slot,const uint8_t* p,size_t n){++writes;present[slot]=true;slots[slot].assign(p,p+std::min(n,cut));if(flip&&!slots[slot].empty())slots[slot][0]^=1;return cut>=n;}
};
static void add(ProfileLibrary& b,const char* text){ProfileName name;assert(name.assign(text,std::strlen(text)));Program p{};p.count=1;p.phases[0].end=2;p.phases[0].stop.timeMs=30000;uint32_t id=0;assert(b.create(b.generation(),name,p,id)==ProfileResult::Ok);}
int main(int argc,char** argv){
    assert(argc==2);MachineView grant{};grant.mode=MachineMode::Storage;
    using R=JournalResult;ProfileLibrary b(limits);ProfileJournal j;FakeIo io;
    assert(j.boot(io,b,false)==R::Busy);assert(j.commit(io,b,grant,true)==R::Unavailable);assert(j.boot(io,b,true)==R::Empty);assert(j.ready());assert(j.boot(io,b,true)==R::Busy);
    add(b,"Espresso");MachineView denied{};denied.mode=MachineMode::Brew;assert(j.commit(io,b,denied,true)==R::Busy);denied.mode=MachineMode::Storage;denied.grant.allowed=true;assert(j.commit(io,b,denied,true)==R::Busy);assert(j.commit(io,b,grant,false)==R::Busy&&!io.writes);
    assert(j.commit(io,b,grant,true)==R::Ok&&j.activeSlot()==0&&j.durableGeneration()==1);assert(j.commit(io,b,grant,true)==R::Unchanged&&io.writes==1);
    auto first=io.slots[0];add(b,"Second");assert(j.commit(io,b,grant,true)==R::Ok&&j.activeSlot()==1&&j.durableGeneration()==2);auto second=io.slots[1];assert(io.slots[0]==first);
    add(b,"Third");std::array<uint8_t,ProfileLibrary::MaxImage> out{};size_t n=0;assert(b.encode(out.data(),out.size(),n));
    for(size_t k=0;k<n;++k){FakeIo cut=io;ProfileJournal writer;ProfileLibrary live(limits);assert(writer.boot(cut,live,true)==R::Ok&&live.generation()==2);cut.cut=k;assert(writer.commit(cut,b,grant,true)==R::IoError&&writer.activeSlot()==1&&writer.durableGeneration()==2);assert(cut.slots[1]==second);ProfileJournal reader;ProfileLibrary recovered(limits);assert(reader.boot(cut,recovered,true)==R::Ok&&recovered.generation()==2);}
    auto corrupt=io;corrupt.flip=true;assert(j.commit(corrupt,b,grant,true)==R::VerifyFailed&&j.activeSlot()==1&&j.uncertain());corrupt.flip=false;const auto attempts=corrupt.writes;assert(j.commit(corrupt,b,grant,true)==R::Unavailable&&corrupt.writes==attempts);ProfileJournal retry;ProfileLibrary previous(limits);assert(retry.boot(corrupt,previous,true)==R::Ok&&previous.generation()==2);assert(retry.commit(corrupt,b,grant,true)==R::Ok&&retry.activeSlot()==0&&retry.durableGeneration()==3);
    ProfileJournal jr;ProfileLibrary br(limits);assert(jr.boot(corrupt,br,true)==R::Ok&&br.generation()==3);
    assert(retry.commit(corrupt,br,grant,true)==R::Unchanged);ProfileLibrary old(limits);add(old,"Old");assert(retry.commit(corrupt,old,grant,true)==R::Conflict);
    auto duplicate=io;duplicate.slots[0]=second;{ProfileJournal q;ProfileLibrary v(limits);assert(q.boot(duplicate,v,true)==R::Ok&&q.activeSlot()==0);}
    ProfileLibrary different(limits);add(different,"Different");add(different,"Second");size_t len=0;assert(different.encode(out.data(),out.size(),len));duplicate.slots[0].assign(out.data(),out.data()+len);{ProfileJournal q;ProfileLibrary v(limits);assert(q.boot(duplicate,v,true)==R::Conflict&&!q.ready()&&!v.count());}
    auto inaccessible=io;inaccessible.error[0]=true;{ProfileJournal q;ProfileLibrary v(limits);assert(q.boot(inaccessible,v,true)==R::IoError&&!q.ready());}
    FakeIo broken;broken.present[0]=true;broken.slots[0]={1};{ProfileJournal q;ProfileLibrary v(limits);assert(q.boot(broken,v,true)==R::Corrupt&&!q.ready()&&!broken.writes);}
    auto unverifiable=io;unverifiable.failVerify=true;{ProfileJournal q;ProfileLibrary v(limits);assert(q.boot(unverifiable,v,true)==R::Ok);assert(q.commit(unverifiable,b,grant,true)==R::IoError&&q.durableGeneration()==2&&q.uncertain());const auto attempts=unverifiable.writes;assert(q.commit(unverifiable,v,grant,true)==R::Unavailable&&unverifiable.writes==attempts);unverifiable.failVerify=false;ProfileJournal recovery;ProfileLibrary restored(limits);assert(recovery.boot(unverifiable,restored,true)==R::Ok&&restored.generation()==3);}
    std::string dir=argv[1],a=dir+"/a.bin",c=dir+"/b.bin";ProfileSlotIo fs(a.c_str(),c.c_str());ProfileLibrary disk(limits);ProfileJournal jd;assert(jd.boot(fs,disk,true)==R::Empty);add(disk,"Disk profile");assert(jd.commit(fs,disk,grant,true)==R::Ok);add(disk,"Another");assert(jd.commit(fs,disk,grant,true)==R::Ok);ProfileJournal reboot;ProfileLibrary loaded(limits);assert(reboot.boot(fs,loaded,true)==R::Ok&&loaded.generation()==2);assert(reboot.commit(fs,loaded,grant,true)==R::Unchanged);
    assert(::truncate(c.c_str(),3)==0);ProfileJournal fallback;ProfileLibrary recovered(limits);assert(fallback.boot(fs,recovered,true)==R::Ok&&recovered.generation()==1);assert(fallback.commit(fs,disk,grant,true)==R::Ok);
    assert(::unlink(a.c_str())==0);assert(::mkdir(a.c_str(),0700)==0);size_t dummy=0;assert(fs.read(0,out.data(),out.size(),dummy)==SlotRead::Invalid);assert(::rmdir(a.c_str())==0);
    std::cout<<n<<" interrupted journal writes retained the previous verified generation. Storage authorization, conflict, readback, corrupt/missing distinction, retry, and real POSIX file round trips passed. Journal workspace bytes="<<sizeof(ProfileJournal)<<".\n";
}
