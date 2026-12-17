// Compile-only native recipe repository. No storage mount, network, task
// launch or physical outputs. The probe never calls this anchor.
#include "../../target/ProfileLibrary.h"
#include "../../target/MachineShadow.h"
#include "../../target/ProfileSlotIo.h"
#include <LittleFS.h>
namespace {
using namespace gaggia::target;
constexpr PhaseLimits limits{12,12,100,200,180000};
ProfileLibrary bank(limits);
ProfileJournal journal(limits);
ProfileSlotIo slots("/littlefs/gaggia-a.bin","/littlefs/gaggia-b.bin");
}
// Never invoked by the probe. Mount only before tasks/outputs; writes only
// with a real controller grant. No auto-format. Integration still pending.
extern "C" __attribute__((noinline)) unsigned gaggia_storage_link_check(bool boot,bool outputsOff,const MachineView& view){
    if(boot){if(!outputsOff||journal.ready())return unsigned(JournalResult::Busy);
        if(!LittleFS.begin(false))return unsigned(JournalResult::Unavailable);
        return unsigned(journal.boot(slots,bank,outputsOff));}
    return unsigned(journal.commit(slots,bank,view,outputsOff));
}
extern "C" __attribute__((noinline)) unsigned gaggia_library_link_check(){
    using namespace gaggia::target;
    ProfileName name{};Program p{};p.count=1;p.phases[0].end=2;p.phases[0].stop.timeMs=1000;
    uint32_t id=0;
    // Separate fixture never invoked by setup/loop, no storage access here.
    if(!name.assign("Fixture",7)||bank.create(bank.generation(),name,p,id)!=ProfileResult::Ok)return 0;
    if(bank.setFavorite(bank.generation(),0,id)!=ProfileResult::Ok)return 0;
    const MachineSettings cfg{{1,170,-.2f,12,150000,30000,20000,20000,180000000},{60,.27f,-.2f,12},50000,120000,{12,12,100,200,180000},{93,140,11,2,3,100,2,4,true,true,900000000},{3000000,8000000,1000000,85,4},50000};
    MachineShadow machine(cfg);
    const auto selected=bank.select(id,1,machine);
    return unsigned(selected)+unsigned(bank.count());
}
