#include "AdaptiveProfilePreview.h"
#include "NativeProfileJson.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <string>
using namespace gaggia::target;
constexpr PhaseLimits limits{12,12,100,200,180000,85,98};
static AdaptiveObservation sample(uint32_t ms,uint64_t t,size_t phase=1){return {1,t,t,2,3,ms,phase,9,2,true,true,true,true};}
int main(int argc,char** argv){assert(argc==2);std::ifstream f(argv[1]);std::string line;NativeRecipe recipe{};unsigned n=0;while(std::getline(f,line)){assert(NativeProfileJson::decode(line.data(),line.size(),limits,recipe)==NativeJsonResult::Ok);auto& p=recipe.program;assert(p.count==3&&p.adaptive.learning==1&&p.stop.timeMs==-1&&p.phases[2].stop.timeMs==-1&&LegacyProgram::validate(p,limits));++n;}assert(n==400);
 auto p=recipe.program;p.phases[1].end=9;p.phases[1].transitionMs=4000;p.phases[1].stop.timeMs=8000;p.adaptive={1,16,100,4000,.8f,3.5f,.5f,1.f};
 for(unsigned i=0;i<1000;++i){AdaptiveProfilePreview a;assert(a.begin(p,limits,1,2,3,250000));uint32_t span=0;for(unsigned j=0;j<23;++j)span+=100u+(i+j)%51;uint32_t ms=7900-span;uint64_t t=10000000;for(unsigned j=0;j<24;++j){assert(a.observe(sample(ms,t)));if(j<23){auto gap=100u+(i+j)%51;ms+=gap;t+=gap*1000;}} // full ring, varying gaps and wrap
   t+=100000;ms=8000;
   if(i%5==0){assert(!a.observe(sample(ms,t,0)));assert(!a.capture(1,2,3,2,8000,t).learned);continue;}
   if(i%5==1){assert(!a.observe(sample(ms-1000,t)));assert(!a.capture(1,2,3,2,8000,t).learned);continue;}
   if(i%5==2){auto s=sample(ms,t);s.fresh=false;assert(!a.observe(s));assert(!a.capture(1,2,3,2,8000,t).learned);continue;}
   if(i%5==3){assert(!a.capture(1,2,3,2,8200,t).learned);continue;}
   auto d=a.capture(1,2,3,2,8000,t);assert(d.learned&&d.target==2);assert(a.capture(1,2,3,2,8000,t+1).learned);assert(!a.capture(1,2,3,3,8000,t+2).learned);assert(!a.capture(1,2,3,2,8001,t+3).learned);assert(!a.capture(1,2,3,2,8000,t).learned);
 }
 std::cout<<n<<" browser-generated recipes accepted by actual native decoder; 1000 full-ring, phase rollback, invalid evidence, repeated boundary and timestamp rollback cases passed. Observer="<<sizeof(AdaptiveProfilePreview)<<" B.\n";
}
