#include "NativeProfileJson.h"
#include <cassert>
#include <iostream>
#include <random>
#include <string>
using namespace gaggia::target;
constexpr PhaseLimits limits{12,8,100,200,180000};
using Buffer=std::array<char,NativeProfileJson::MaxBytes>;
static NativeRecipe sample(unsigned seed,size_t count){NativeRecipe v{};const char* name=u8"Caf\u00e9 \" \\ \U0001f375";assert(v.name.assign(name,std::strlen(name)));v.program.count=count;v.program.stop={30000,36.25f,99.5f};std::mt19937 rng(seed);std::uniform_real_distribution<float> random(0,7.f);
    for(size_t i=0;i<count;++i){auto& x=v.program.phases[i];x.meta={bool(i%2),bool(i%3),bool(i%4),bool(i%5),random(rng),random(rng),random(rng)};x.start=i%3?-1:random(rng);x.end=random(rng);x.restriction=i%2?-1:random(rng);x.curve=Curve(i%5);x.transitionMs=uint32_t(i*1000);x.stop={int32_t(i*1000),9,1,5,1,36,12};}return v;}
static std::string encode(const NativeRecipe& v){Buffer b{};size_t n=0;assert(NativeProfileJson::encode(v,limits,b.data(),b.size(),n)==NativeJsonResult::Ok);return {b.data(),n};}
static void sameLibraryImage(const NativeRecipe& a,const NativeRecipe& b){
    ProfileLibrary x(limits),y(limits);uint32_t id=0;
    assert(x.create(0,a.name,a.program,id)==ProfileResult::Ok);
    assert(y.create(0,b.name,b.program,id)==ProfileResult::Ok);
    std::array<uint8_t,ProfileLibrary::MaxImage> xa{},ya{};size_t nx=0,ny=0;
    assert(x.encode(xa.data(),xa.size(),nx)&&y.encode(ya.data(),ya.size(),ny));
    assert(nx==ny&&std::memcmp(xa.data(),ya.data(),nx)==0);
}
static bool parse(const std::string& s,NativeRecipe& v){return NativeProfileJson::decode(s.data(),s.size(),limits,v)==NativeJsonResult::Ok;}
static std::string replace(std::string s,const std::string& a,const std::string& b){auto p=s.find(a);assert(p!=std::string::npos);s.replace(p,a.size(),b);return s;}
int main(){NativeRecipe out{};size_t phases=0;
    for(unsigned i=0;i<1000;++i){auto v=sample(i,1+i%16);auto s=encode(v);assert(parse(s,out));assert(encode(out)==s);sameLibraryImage(v,out);phases+=v.program.count;}
    auto v=sample(10,16);auto s=encode(v);auto original=encode(out);for(size_t n=0;n<s.size();++n){assert(NativeProfileJson::decode(s.data(),n,limits,out)!=NativeJsonResult::Ok);assert(encode(out)==original);}
    auto small=encode(sample(2,1));
    for(auto bad:{replace(small,"\"format\"","\"unknown\""),replace(small,"\"name\"","\"format\""),replace(small,"\"predictive\"","\"target\""),replace(small,"gaggia-native-v1","gaggia-native-v2"),replace(small,"30000","30000.0"),replace(small,"30000","01"),replace(small,"36.25","1e309"),replace(small,"36.25","1e-500"),replace(small,"36.25","1e-40"),replace(small,"36.25","NaN"),replace(small,"36.25","true"),replace(small,"36.25","-1.00000001"),replace(small,"36.25","101"),replace(small,"36.25","+1"),replace(small,"36.25","1."),replace(small,"36.25","1e"),small+" {}",small+std::string(1,'\0'),std::string(16385,' '),replace(small,"\"name\":","\"id\":1,\"name\":")}){assert(!parse(bad,out));assert(encode(out)==original);}
    auto raw=std::string("{\"phases\":[{\"stop\":[1000,-1,-1,-1,-1,-1,-1],\"target\":[-1,2,-1,4,0],\"predictive\":[false,false,false,false,0,0,0]}],\"stop\":[-1,-1,-1],\"name\":\"Caf\\u00e9 \\ud83c\\udf75\",\"format\":\"gaggia-native-v1\"}");
    assert(parse(raw,out));assert(std::string(out.name.bytes.data(),out.name.size)==u8"Caf\u00e9 \U0001f375");
    for(const char* x:{"\\ud800","\\udc00","\\ud800\\u0000","\\u0000","\\u202e","\\n"})assert(!parse(replace(raw,"Caf\\u00e9 \\ud83c\\udf75",x),out));
    assert(!parse(replace(raw,"[-1,2,-1,4,0]","[-1,9,-1,4,0]"),out)); // mode-specific flow limit
    auto canonical=encode(out);Buffer b{};size_t length=42;for(size_t n=0;n<canonical.size();++n){assert(NativeProfileJson::encode(out,limits,b.data(),n,length)==NativeJsonResult::NoSpace);assert(!length);}
    assert(NativeProfileJson::encode(out,limits,b.data(),canonical.size(),length)==NativeJsonResult::Ok&&length==canonical.size());
    ProfileLibrary bank(limits);uint32_t id=9;assert(insertNativeRecipe(bank,1,out,id)==ProfileResult::Conflict&&!id&&!bank.count());assert(insertNativeRecipe(bank,0,out,id)==ProfileResult::Ok&&id==1&&bank.count()==1);assert(encode({bank.find(id)->name,bank.find(id)->program})==canonical);
    // Corruption may produce another valid recipe: never assume mutation is
    // inherently invalid. All accepted variants must be valid and round-trip.
    std::mt19937 rng(2026);unsigned rejected=0,accepted=0;for(unsigned i=0;i<5000;++i){auto m=small;m[rng()%m.size()]=char(rng()%256);NativeRecipe candidate{};if(parse(m,candidate)){++accepted;NativeRecipe again{};assert(parse(encode(candidate),again));assert(encode(candidate)==encode(again));}else ++rejected;}
    std::cout<<"1000 native JSON round trips and binary library equivalence checks, "<<phases<<" phases, "<<s.size()<<" truncated prefixes rejected; "<<canonical.size()<<" output-capacity checks; 5000 mutations ("<<rejected<<" rejected, "<<accepted<<" valid round trips). Unicode, schema, numerical bounds and explicit revision-checked insertion passed.\n";
}
