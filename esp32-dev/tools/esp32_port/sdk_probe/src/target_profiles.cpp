// Compile-only native recipe repository. No storage mount, network, task
// launch or physical outputs. The probe never calls this anchor.
#include "../../target/ProfileLibrary.h"
#include "../../target/MachineShadow.h"
extern "C" __attribute__((noinline)) unsigned gaggia_library_link_check(){
    using namespace gaggia::target;
    // Static objects keep large fixture buffers off the task stack and make
    // their RAM cost visible in the target build. Not an operational service.
    static ProfileLibrary bank({12,12,100,200,180000}),scratch({12,12,100,200,180000});
    static std::array<uint8_t,ProfileLibrary::MaxImage> a{},b{};
    ProfileName name{};Program p{};p.count=1;p.phases[0].end=2;p.phases[0].stop.timeMs=1000;
    uint32_t id=0;size_t n=0,m=0;
    if(!name.assign("Fixture",7)||bank.create(bank.generation(),name,p,id)!=ProfileResult::Ok||!bank.encode(a.data(),a.size(),n))return 0;
    if(bank.setFavorite(bank.generation(),0,id)!=ProfileResult::Ok||!bank.encode(b.data(),b.size(),m))return 0;
    const auto r=bank.recover(a.data(),n,b.data(),m,scratch);
    const MachineSettings cfg{{1,170,-.2f,12,150000,30000,20000,20000,180000000},{60,.27f,-.2f,12},50000,120000,{12,12,100,200,180000},{93,140,11,2,3,100,2,4,true,true,900000000},{3000000,8000000,1000000,85,4},50000};
    MachineShadow machine(cfg);
    const auto selected=bank.select(id,1,machine);
    return unsigned(r)+unsigned(selected)+unsigned(bank.count());
}
