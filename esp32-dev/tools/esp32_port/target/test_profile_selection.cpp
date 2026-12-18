#include "ProfileSelection.h"
#include "ProfileCatalog.h"
#include <thread>
#include "MachineShadow.h"
#include "ShadowTransaction.h"
#include <cassert>
#include <iostream>
using namespace gaggia::target;
using namespace gaggia::control;
using namespace gaggia::simulation;
constexpr PhaseLimits limits{12,12,100,200,180000};
static ProfileName named(const char* s){ProfileName n;assert(n.assign(s,std::strlen(s)));return n;}
static void integrated(){
    ProfileLibrary bank(limits);uint32_t id=0;Program p{};p.count=1;p.phases[0].end=2;p.phases[0].stop.timeMs=500;
    assert(bank.create(0,named("Original"),p,id)==ProfileResult::Ok);
    for(unsigned rate:{50u,60u,100u,120u}){
        MachineSettings settings{{1,170,-.2f,12,150000,30000,20000,20000,180000000},{rate==50||rate==100?50u:60u,.27f,-.2f,12},50000,120000,limits,{93,140,11,2,3,100,2,4,true,true,200000},{3000000,8000000,1000000,85,4},50000};
        MachineShadow m(settings);assert(m.selectManual(2,0));ProfileSelection channel;SelectionReceipt receipt{};uint32_t ticket=0;
        LineTiming t{};assert(timingFor(rate,t));ShadowPump pump;assert(pump.reset(0));uint64_t now=0;for(int i=0;i<33;++i){now+=t.nominalUs;pump.edge(now,[](uint64_t){return true;});}
        uint64_t edge=now+t.nominalUs,alarm=UINT64_MAX,ctl=now;bool brew=false;
        auto step=[&](){now=std::min({edge,alarm,ctl});if(now==alarm){pump.expired(now);alarm=UINT64_MAX;}if(now==edge){pump.edge(now,[](uint64_t){return true;});if(pump.stats().pending)alarm=now+t.gateUs;edge+=t.nominalUs;}if(now==ctl){MachineInput in{{93,now,true},{3,now,true},brew?Selection::Brew:Selection::None,brew,false};ShadowTransaction plan(now,pump.stats());m.tick(now,in,plan);assert(plan.commit(now,20000,pump));ctl+=5000;}assert(pump.stats().fault==ShadowFault::None);};
        auto until=[&](MachineMode mode,uint64_t span){uint64_t end=now+span;while(m.view().mode!=mode&&now<end)step();assert(m.view().mode==mode);};
        until(MachineMode::Idle,100000);
        auto edited=p;edited.phases[0].stop.timeMs=1500;auto rev=bank.find(id)->revision;
        assert(channel.submit(bank,bank.generation(),id,rev,ticket)==ProfileResult::Ok);
        assert(bank.replace(bank.generation(),id,rev,named("Edited"),edited)==ProfileResult::Ok);
        assert(channel.consume(m,{}));assert(channel.take(receipt)&&receipt.result==SelectionResult::Applied&&receipt.recipe.revision==rev);
        brew=true;until(MachineMode::Brew,100000);auto start=now;
        assert(channel.submit(bank,bank.generation(),id,rev,ticket)==ProfileResult::Conflict);assert(channel.submit(bank,bank.generation(),id,rev+1,ticket)==ProfileResult::Ok);assert(channel.consume(m,{})&&channel.take(receipt)&&receipt.result==SelectionResult::Busy);
        until(MachineMode::ShotComplete,2000000);assert(now-start>=500000&&now-start<550000);
        brew=false;until(MachineMode::Idle,100000);assert(channel.submit(bank,bank.generation(),id,rev+1,ticket)==ProfileResult::Ok);MachineInput held{};held.brew=true;assert(channel.consume(m,held)&&channel.take(receipt)&&receipt.result==SelectionResult::Busy);assert(channel.submit(bank,bank.generation(),id,rev+1,ticket)==ProfileResult::Ok);assert(channel.consume(m,{})&&channel.take(receipt)&&receipt.result==SelectionResult::Applied);
        brew=true;until(MachineMode::Brew,100000);start=now;until(MachineMode::ShotComplete,2000000);assert(now-start>=1500000&&now-start<1550000);
        brew=false;until(MachineMode::Idle,100000);
        assert(channel.submitManual(1000,0,ticket)==ProfileResult::Ok&&channel.consume(m,{})&&channel.take(receipt)&&receipt.result==SelectionResult::Invalid);
        assert(channel.selected().id==id&&channel.selected().revision==rev+1);
        assert(channel.submitManual(2,0,ticket)==ProfileResult::Ok&&channel.consume(m,{})&&channel.take(receipt)&&receipt.result==SelectionResult::Applied&&receipt.manual&&m.manualSelected()&&!channel.selected().id);
        assert(bank.replace(bank.generation(),id,rev+1,named("Original"),p)==ProfileResult::Ok);
    }
    std::cout<<"4 active-shot edit isolation and 4 subsequent revision selection cases passed across 50/60/100/120 Hz.\n";
}
static void catalog(){
    ProfileLibrary b(limits);Program p{};p.count=1;p.phases[0].end=2;p.phases[0].stop.timeMs=500;
    uint32_t id=0;CatalogPage page{};ProfileRecord detail{};
    assert(catalogPage(b,0,0,page)==ProfileResult::Ok&&page.count==0&&page.total==0);
    for(unsigned i=0;i<8;++i)assert(b.create(b.generation(),named(u8"Caf\u00e9"),p,id)==ProfileResult::Ok);
    assert(b.setFavorite(8,2,7)==ProfileResult::Ok);
    assert(catalogPage(b,9,0,page)==ProfileResult::Ok&&page.count==4&&page.total==8&&page.entries[0].id==1&&page.entries[3].id==4&&page.favorites[2]==7);
    assert(catalogPage(b,9,4,page)==ProfileResult::Ok&&page.count==4&&page.entries[0].id==5&&page.entries[3].id==8);
    assert(catalogPage(b,9,8,page)==ProfileResult::Ok&&!page.count);
    assert(catalogPage(b,9,9,page)==ProfileResult::Invalid&&!page.count);
    assert(profileDetail(b,9,7,1,detail)==ProfileResult::Ok&&detail.id==7&&detail.program.count==1);
    assert(b.erase(9,1,1)==ProfileResult::Ok);
    assert(catalogPage(b,9,4,page)==ProfileResult::Conflict&&!page.count);
    assert(profileDetail(b,9,7,1,detail)==ProfileResult::Conflict&&!detail.id);
    assert(profileDetail(b,10,1,1,detail)==ProfileResult::Missing);
    assert(profileDetail(b,10,7,2,detail)==ProfileResult::Conflict);
    assert(catalogPage(b,10,4,page)==ProfileResult::Ok&&page.count==3&&page.entries[0].id==6&&page.entries[2].id==8);
    std::cout<<"Generation-checked catalog paging, favorites and detail lookup passed.\n";
}
int main(){
    integrated();catalog();
    ProfileLibrary b(limits);ProfileSelection q;uint32_t id=0,ticket=0;
    Program p{};p.count=1;p.phases[0].end=2;p.phases[0].stop.timeMs=500;
    assert(b.create(0,named("Original"),p,id)==ProfileResult::Ok);
    MachineSettings settings{{1,170,-.2f,12,150000,30000,20000,20000,180000000},{60,.27f,-.2f,12},50000,120000,limits,{93,140,11,2,3,100,2,4,true,true,200000},{3000000,8000000,1000000,85,4},50000};
    MachineShadow m(settings); // startup: all requests rejected, never actuate
    SelectionReceipt receipt{};assert(!q.take(receipt)&&!q.consume(m,{}));
    assert(q.submit(b,0,id,1,ticket)==ProfileResult::Conflict&&!ticket);
    assert(q.submit(b,1,999,1,ticket)==ProfileResult::Missing);
    assert(q.submitManual(-1,0,ticket)==ProfileResult::Invalid);
    constexpr unsigned count=10000;
    std::thread consumer([&](){for(unsigned i=0;i<count;++i){while(!q.consume(m,{}))std::this_thread::yield();}});
    for(unsigned i=0;i<count;++i){
        if(i)assert(b.replace(i,id,i,named("Edited"),p)==ProfileResult::Ok);
        assert(q.submit(b,i+1,id,i+1,ticket)==ProfileResult::Ok&&ticket==i+1);
        uint32_t other=0;assert(q.submitManual(2,0,other)==ProfileResult::Busy&&!other);
        while(!q.take(receipt))std::this_thread::yield();
        assert(receipt.ticket==ticket&&receipt.recipe.id==id&&receipt.recipe.revision==i+1&&receipt.result==SelectionResult::Busy);
    }
    consumer.join();
    assert(q.submitManual(2,0,ticket)==ProfileResult::Ok&&q.consume(m,{})&&q.take(receipt)&&receipt.manual&&receipt.result==SelectionResult::Busy);
    std::cout<<"10000 concurrent SPSC handoffs with exact revision receipts; 4 integrated shot pairs, held-switch rejection and startup rejection passed. Mailbox bytes="<<sizeof(ProfileSelection)<<".\n";
}
