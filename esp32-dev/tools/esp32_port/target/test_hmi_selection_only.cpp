#include "HmiSelectionBridge.h"
#include <cassert>
#include <iostream>
using namespace gaggia::target;
int main(){
 for(int page=-1;page<=16;++page)for(unsigned trigger=0;trigger<256;++trigger){
  auto route=hmiTriggerRoute(trigger,page);
  assert((route==HmiTriggerRoute::Select)==(page==0&&trigger==7));
  assert((route==HmiTriggerRoute::SaveStatus)==(page>=0&&page<=15&&trigger==8));
 }
 HmiFavoriteQuery q;FavoriteIntent intent{};uint64_t now=100;
 assert(!q.trigger(now,1,3,now));assert(q.trigger(now,1,0,now));
 std::string sent;while(q.sending())q.send(now,[&](const uint8_t* p,size_t){sent.push_back(char(*p));return size_t(1);});
 assert(sent==std::string("get pId\xff\xff\xff",10));assert(q.number(now,2,intent)&&intent.slot==1&&intent.page==0&&intent.generation==1);
 assert(q.trigger(now,1,0,now));q.generationChanged(2);assert(!q.send(now,[](const uint8_t*,size_t n){return n;}));assert(!q.number(now,1,intent));q.reset();
 assert(q.trigger(now,1,0,now));q.send(now,[](const uint8_t*,size_t n){return n;});q.pageChanged(3);assert(!q.number(now,1,intent));q.reset();
 assert(q.trigger(now,1,0,now));q.send(now,[](const uint8_t*,size_t n){return n;});assert(!q.number(now+HmiFavoriteQuery::Timeout+1,1,intent));
 constexpr PhaseLimits limits{12,12,100,200,180000};ProfileLibrary bank(limits);ProfileSelection selection;ProfileApi api(bank,selection,limits,{20,1000000});HmiSelectionBridge bridge;HmiSelectionStatus receipt{};
 bridge.poll(now,api,0);assert(bridge.submit({0,0,now,static_cast<HmiAction>(2),0,3}));bridge.poll(now,api,0);assert(bridge.take(receipt)&&receipt.admission==ProfileResult::Invalid&&bank.generation()==0);
 assert(bridge.submit({0,0,now,HmiAction::SaveStatus,0,3}));bridge.poll(now,api,0);assert(bridge.take(receipt)&&receipt.admission==ProfileResult::Ok&&bank.generation()==0);
 assert(bridge.submit({1,0,now,HmiAction::SelectFavorite,0,0}));bridge.poll(now,api,0);assert(bridge.take(receipt)&&receipt.admission==ProfileResult::Conflict);
 assert(bridge.submit({0,0,now,HmiAction::SelectFavorite,0,0}));bridge.poll(now,api,0);assert(bridge.take(receipt)&&receipt.admission==ProfileResult::Missing);
 NativeRecipe recipe{};assert(recipe.name.assign("Example",7));recipe.program.count=1;recipe.program.phases[0].end=2;recipe.program.phases[0].stop.timeMs=30000;uint32_t id=0;
 assert(bank.create(0,recipe.name,recipe.program,id)==ProfileResult::Ok);assert(bank.setFavorite(1,0,id)==ProfileResult::Ok);
 assert(bridge.submit({2,0,now,HmiAction::SelectFavorite,7,0}));bridge.poll(now,api,2);assert(bridge.pending()&&!bridge.take(receipt));
 MachineSettings settings{{1,170,-.2f,12,150000,30000,20000,20000,180000000},{60,.27f,-.2f,12},50000,120000,limits,{93,140,11,2,3,100,2,4,true,true,200000},{3000000,8000000,1000000,85,4},50000};MachineShadow machine(settings);
 assert(selection.consume(machine,{}));bridge.poll(now,api,2);assert(bridge.take(receipt)&&receipt.admission==ProfileResult::Ok&&receipt.receipt.result==SelectionResult::Busy&&receipt.receipt.recipe.id==id&&receipt.context==7&&bank.generation()==2);
 std::cout<<"PASS: 4608 selection-only route checks, fragmented favorite query, page/generation/timeout invalidation, invalid action, read-only status, stale and missing selection, native favorite receipt and busy denial. Host query/bridge bytes "<<sizeof(q)<<"/"<<sizeof(bridge)<<".\n";
}
