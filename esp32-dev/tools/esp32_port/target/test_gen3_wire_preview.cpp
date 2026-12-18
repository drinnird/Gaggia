// Host-only differential harness: length-prefixed raw JSON; one result line
// per input, with exact spans so Python can independently compare all fields.
#include "Gen3ProfilePreview.h"
#include <iostream>
#include <vector>
#include <cassert>
using namespace gaggia::target;
static void span(unsigned pos,unsigned len){std::cout<<' '<<pos<<':'<<len;}
static void num(const Gen3Number& n){span(n.wire.offset,n.wire.length);std::cout<<':'<<n.positive;}
static void dump(const Gen3Preview& p,Gen3ScreenResult screen){
    std::cout<<"OK "<<unsigned(screen)<<' '<<p.count<<' '<<p.issues<<' '<<int(p.manualPressure)<<' '<<int(p.manualFlow);span(p.name.offset,p.name.length);num(p.temperature);
    for(auto x:p.global)num(x);
    for(auto x:p.recipe)num(x);
    for(size_t i=0;i<p.count;++i){const auto& v=p.phases[i];std::cout<<' '<<unsigned(v.type)<<' '<<v.targetPresent<<' '<<unsigned(v.curve)<<' '<<int(v.skip)<<' '<<v.issues;
        span(v.name.offset,v.name.length);num(v.restriction);num(v.temperature);for(auto x:v.target)num(x);for(auto x:v.stops)num(x);
    }
    std::cout<<'\n';
}
int main(){
    static_assert(!Gen3Preview::executable,"Community preview cannot execute");
    Gen3Preview p{};
    assert(Gen3ProfilePreview::screen("{}",2,{},p)==Gen3ScreenResult::InvalidPolicy);
    std::cerr<<"Gen3Preview host index bytes: "<<sizeof p<<'\n';
    for(;;){unsigned char b[4];std::cin.read(reinterpret_cast<char*>(b),4);if(std::cin.eof())break;assert(std::cin.good());
        const uint32_t len=uint32_t(b[0])|(uint32_t(b[1])<<8)|(uint32_t(b[2])<<16)|(uint32_t(b[3])<<24);assert(len<=20000);
        std::vector<char> data(len);if(len)std::cin.read(data.data(),len);assert(std::cin.good());
        const Gen3ScreenPolicy policy{80000,100000,10000,8000,60000,120000,80000,30000,4000};
        auto screen=Gen3ProfilePreview::screen(data.data(),len,policy,p);
        auto r=Gen3ProfilePreview::parse(data.data(),len,p);
        if(r==Gen3Result::PreviewOnly){assert(p.count>0&&p.count<=p.Capacity);dump(p,screen);}else{assert(p.count==0&&!p.name.present()&&!p.temperature.wire.present());std::cout<<"REJECT\n";}
    }
}
