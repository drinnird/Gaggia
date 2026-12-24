#include "MachineNameService.h"
#include "ProfileSlotIo.h"
#include <cassert>
#include <iostream>
#include <string>
using namespace gaggia::target;
int main(int argc,char** argv){
    assert(argc==2);std::string a=std::string(argv[1])+"/name-a",b=std::string(argv[1])+"/name-b";ProfileSlotIo io(a.c_str(),b.c_str());
    constexpr BootStoragePermit boot{true,true,true};MachineNameService<ProfileSlotIo> name(io);assert(name.boot(boot)==JournalResult::Empty);assert(std::string(name.value().data())=="Gaggia");
    char out[256]{};VerifiedAccess full{true,true,true,true,true};auto put=[&](std::string_view body,bool allow=true,VerifiedAccess access={true,true,true,true,true}){return name.handle({ApiMethod::Put,"/api/v1/machine-name","application/octet-stream",body},access,allow,out,sizeof out).status;};
    assert(put("0 Coffee Lab",false)==503&&put("0 Coffee Lab",true,{})==401);
    assert(put("0 bad\"name")==400&&put("0  spaces")==400&&put("1 Stale")==409);
    assert(put("0 Coffee Lab")==202&&name.pending()&&std::string(name.value().data())=="Gaggia"&&name.flush({})==JournalResult::Busy);
    MaintenanceStoragePermit permit{true,true,true,{}};permit.view.mode=MachineMode::Storage;
    assert(name.flush(permit)==JournalResult::Ok&&std::string(name.value().data())=="Coffee Lab");
    assert(put("1 Coffee Lab")==200&&put("1 Other")==202);name.cancelPending();assert(!name.pending());
    MachineNameService<ProfileSlotIo> reboot(io);assert(reboot.boot(boot)==JournalResult::Ok&&std::string(reboot.value().data())=="Coffee Lab");
    assert(reboot.handle({ApiMethod::Get,"/api/v1/machine-name",{},{}},full,false,out,sizeof out).status==200&&std::string(out).find("gaggia.local")!=std::string::npos);
    std::cout<<"PASS: authenticated machine display/discovery name, invalid input and stale revision rejection, maintenance-only commit, canceled draft and reboot restoration. No DNS or TLS identity changes.\n";
}
