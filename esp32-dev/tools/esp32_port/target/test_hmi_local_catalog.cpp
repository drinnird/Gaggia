#include "HmiLocalCatalog.h"
#include <cassert>
#include <iostream>
using namespace gaggia::target;
int main(){
    PhaseLimits l{12,8,100,200,180000};ProfileLibrary bank(l);ProfileSelection selection;ProfileApi api(bank,selection,l,{20,1000000});HmiLocalCatalog catalog;
    LocalProfilePage p{};uint32_t id=0,ticket=0;ProfileName name;assert(name.assign("Caf\xc3\xa9 \"x\"",9));
    Program program{};program.count=1;program.phases[0].end=2;program.phases[0].stop.timeMs=1000;
    for(int i=0;i<8;++i)assert(bank.create(bank.generation(),name,program,id)==ProfileResult::Ok);
    assert(catalog.open(api,0,p)==ProfileResult::Ok&&p.count==3&&p.total==8);auto old=p.token;
    assert(std::string(p.rows[0].label.data())!=std::string(p.rows[1].label.data()));assert(std::string(p.rows[0].label.data()).find('"')==std::string::npos);
    assert(catalog.open(api,3,p)==ProfileResult::Ok&&p.rows[0].id==4);
    assert(catalog.select(api,old,0,ticket)==ProfileResult::Conflict&&!ticket);
    assert(catalog.select(api,p.token,3,ticket)==ProfileResult::Invalid&&!ticket);
    assert(catalog.open(api,6,p)==ProfileResult::Ok&&p.count==2&&p.rows[1].id==8);
    assert(bank.replace(bank.generation(),8,1,name,program)==ProfileResult::Ok);
    assert(catalog.select(api,p.token,1,ticket)==ProfileResult::Conflict&&!ticket);
    assert(catalog.open(api,6,p)==ProfileResult::Ok&&p.rows[1].revision==2);
    assert(catalog.select(api,p.token,1,ticket)==ProfileResult::Ok&&ticket);
    assert(catalog.select(api,p.token,1,ticket)==ProfileResult::Conflict&&!ticket);
    assert(api.submitLocalManual(true,6,2,ticket)==ProfileResult::Busy&&!ticket);
    MachineSettings settings{{1,170,-.2f,12,150000,30000,20000,20000,180000000},{60,.27f,-.2f,12},50000,120000,l,{93,140,11,2,3,100,2,4,true,true,200000},{3000000,8000000,1000000,85,4},50000};MachineShadow machine(settings);
    SelectionReceipt receipt{};assert(selection.consume(machine,{})&&api.takeLocalReceipt(receipt)&&receipt.recipe.id==8&&receipt.recipe.revision==2&&receipt.result==SelectionResult::Busy);
    assert(api.submitLocalManual(true,0,2,ticket)==ProfileResult::Invalid&&!ticket);
    assert(api.submitLocalManual(true,6,2,ticket)==ProfileResult::Ok&&ticket);
    assert(selection.consume(machine,{})&&api.takeLocalReceipt(receipt)&&receipt.manual&&receipt.result==SelectionResult::Busy);
    catalog.invalidate();assert(catalog.select(api,p.token,0,ticket)==ProfileResult::Conflict);
    assert(catalog.open(api,1,p)==ProfileResult::Invalid&&!p.token);
    std::cout<<"Local catalog: 3-page selection, alias disambiguation, stale/replayed token, changed revision, busy receipt and manual selection admission passed.\n";
}
