#include "ProfileLibrary.h"
#include "FactoryProfiles.h"
#include "MachineShadow.h"
#include "ShadowTransaction.h"
#include <cassert>
#include <iostream>
#include <random>
using namespace gaggia::target;
using namespace gaggia::control;
using namespace gaggia::simulation;
constexpr PhaseLimits limits{12,12,100,200,180000};
using Image=std::array<uint8_t,ProfileLibrary::MaxImage>;
static size_t encode(const ProfileLibrary& b,Image& a){size_t n=0;assert(b.encode(a.data(),a.size(),n));return n;}
static void fixCrc(Image& a,size_t n){auto c=ProfileLibrary::checksum(a.data(),n-4);for(unsigned i=0;i<4;++i)a[n-4+i]=uint8_t(c>>(8*i));}
static ProfileName named(const char* s){ProfileName n;assert(n.assign(s,std::strlen(s)));return n;}
static Program recipe(unsigned seed,size_t phases){
    Program p{};p.count=phases;p.stop={int32_t(30000+seed),36.25f,99.f};
    for(size_t i=0;i<phases;++i){auto& x=p.phases[i];x.meta={bool(i%2),bool(i%3),bool(i%4),bool(i%5),3.f,4.f,5.f};x.start=1.f+i*.1f;x.end=2.f+seed*.01f;x.restriction=i%2?-1.f:3.f;x.curve=Curve(i%5);x.transitionMs=1000+i;x.stop={int32_t(1000+i),9,1,5,1,36,12};}return p;
}
static void integrated(){
    ProfileLibrary bank(limits);uint32_t id=0;Program p{};p.count=1;p.phases[0].end=2;p.phases[0].stop.timeMs=500;
    assert(bank.create(0,named("Original"),p,id)==ProfileResult::Ok);
    for(unsigned rate:{50u,60u,100u,120u}){
        MachineSettings settings{{1,170,-.2f,12,150000,30000,20000,20000,180000000},{rate==50||rate==100?50u:60u,.27f,-.2f,12},50000,120000,limits,{93,140,11,2,3,100,2,4,true,true,200000},{3000000,8000000,1000000,85,4},50000};
        MachineShadow m(settings);assert(bank.select(id,bank.find(id)->revision,m)==ProfileResult::Ok);
        LineTiming t{};assert(timingFor(rate,t));ShadowPump pump;assert(pump.reset(0));uint64_t now=0;for(int i=0;i<33;++i){now+=t.nominalUs;pump.edge(now,[](uint64_t){return true;});}
        uint64_t edge=now+t.nominalUs,alarm=UINT64_MAX,ctl=now;bool brew=false;
        auto step=[&](){now=std::min({edge,alarm,ctl});if(now==alarm){pump.expired(now);alarm=UINT64_MAX;}if(now==edge){pump.edge(now,[](uint64_t){return true;});if(pump.stats().pending)alarm=now+t.gateUs;edge+=t.nominalUs;}if(now==ctl){MachineInput in{{93,now,true},{3,now,true},brew?Selection::Brew:Selection::None,brew,false};ShadowTransaction plan(now,pump.stats());m.tick(now,in,plan);assert(plan.commit(now,20000,pump));ctl+=5000;}assert(pump.stats().fault==ShadowFault::None);};
        auto until=[&](MachineMode mode,uint64_t span){uint64_t end=now+span;while(m.view().mode!=mode&&now<end)step();assert(m.view().mode==mode);};
        until(MachineMode::Idle,100000);brew=true;until(MachineMode::Brew,100000);auto start=now;
        auto edited=p;edited.phases[0].stop.timeMs=1500;auto rev=bank.find(id)->revision;
        assert(bank.replace(bank.generation(),id,rev,named("Edited"),edited)==ProfileResult::Ok);
        assert(bank.select(id,rev,m)==ProfileResult::Conflict);assert(bank.select(id,rev+1,m)==ProfileResult::Busy);
        until(MachineMode::ShotComplete,2000000);assert(now-start>=500000&&now-start<550000);
        brew=false;until(MachineMode::Idle,100000);assert(bank.select(id,rev+1,m)==ProfileResult::Ok);
        brew=true;until(MachineMode::Brew,100000);start=now;until(MachineMode::ShotComplete,2000000);assert(now-start>=1500000&&now-start<1550000);
        assert(bank.replace(bank.generation(),id,rev+1,named("Original"),p)==ProfileResult::Ok);
    }
    std::cout<<"4 active-shot edit isolation and 4 subsequent revision selection cases passed across 50/60/100/120 Hz.\n";
}
int main(){
    { const PhaseLimits factoryLimits{12,12,100,200,180000,85,98};
      ProfileLibrary with(factoryLimits,NativeFactoryProfiles,NativeFactoryCount), restored(factoryLimits,NativeFactoryProfiles,NativeFactoryCount), missing(factoryLimits);
      const auto id=NativeFactoryProfiles[0].id;assert(with.factoryCount()==NativeFactoryCount);
      assert(with.setFavorite(0,0,id)==ProfileResult::Ok&&with.count()==0);
      assert(with.setFavorite(with.generation(),1,id)==ProfileResult::Ok&&with.favorite(0)==0&&with.favorite(1)==id);
      assert(with.setFavorite(with.generation(),2,ProfileLibrary::FactoryIdBase+6)==ProfileResult::Missing);
      Image img{};size_t n=encode(with,img);assert(restored.restore(img.data(),n)&&restored.favorite(1)==id&&restored.count()==0);assert(!missing.restore(img.data(),n));
    }

    ProfileLibrary b(limits),dest(limits);Image a{},c{},out{};
    assert(ProfileLibrary::checksum(reinterpret_cast<const uint8_t*>("123456789"),9)==0xcbf43926u);
    auto name=named(u8"Caf\u00e9 \u6d45\u714e\u308a \u2615");
    const char* invalid[]={"", " ", "a\n", "\xc0\x80", "\xed\xa0\x80", "\xf4\x90\x80\x80", "\xe2\x80\xae", "\x80", "\xe2\x82"};
    for(auto x:invalid){auto n=name;assert(!n.assign(x,std::strlen(x)));assert(n.size==name.size&&n.bytes==name.bytes);}
    char longName[97];std::memset(longName,'x',sizeof longName);assert(!name.assign(longName,sizeof longName));assert(!name.assign("a\0b",3));
    auto empty=encode(b,a);assert(empty==37&&dest.restore(a.data(),empty)&&dest.count()==0);
    uint32_t id=0;assert(b.create(1,name,recipe(0,1),id)==ProfileResult::Conflict&&!id);
    for(size_t i=0;i<8;++i){assert(b.create(b.generation(),name,recipe(unsigned(i),i+1),id)==ProfileResult::Ok);assert(id==i+1);}
    assert(b.create(b.generation(),name,recipe(0,1),id)==ProfileResult::Full&&!id);
    assert(b.setFavorite(b.generation(),0,1)==ProfileResult::Ok);assert(b.setFavorite(b.generation(),4,1)==ProfileResult::Ok&&b.favorite(0)==0&&b.favorite(4)==1);
    assert(b.setFavorite(b.generation(),1,999)==ProfileResult::Missing);assert(b.setFavorite(b.generation(),5,1)==ProfileResult::Invalid);
    auto gen=b.generation();assert(b.replace(gen-1,1,1,name,recipe(0,1))==ProfileResult::Conflict);assert(b.replace(gen,1,2,name,recipe(0,1))==ProfileResult::Conflict);
    auto bad=recipe(0,1);bad.phases[0].end=std::numeric_limits<float>::quiet_NaN();assert(b.replace(gen,1,1,name,bad)==ProfileResult::Invalid&&b.generation()==gen);
    assert(b.replace(gen,1,1,name,recipe(3,16))==ProfileResult::Ok&&b.find(1)->revision==2);
    auto n=encode(b,a);assert(dest.restore(a.data(),n));assert(n==encode(dest,out)&&!std::memcmp(a.data(),out.data(),n));
    assert(!dest.restore(reinterpret_cast<const uint8_t*>(&dest),sizeof dest));size_t z=123;assert(!dest.encode(out.data(),n-1,z)&&!z);
    unsigned flips=0;for(size_t i=0;i<n;++i)for(unsigned bit=0;bit<8;++bit){a[i]^=uint8_t(1u<<bit);assert(!dest.restore(a.data(),n));a[i]^=uint8_t(1u<<bit);++flips;}
    for(size_t i=0;i<n;++i)assert(!dest.restore(a.data(),i));
    assert(dest.generation()==b.generation()&&encode(dest,out)==n&&!std::memcmp(a.data(),out.data(),n));
    auto corrupt=[&](size_t offset,uint8_t value){c=a;c[offset]=value;fixCrc(c,n);assert(!dest.restore(c.data(),n));};
    corrupt(0,0);corrupt(12,9);corrupt(8,0);corrupt(29,99);corrupt(33,0);corrupt(37,0);corrupt(41,0);corrupt(42,0);corrupt(42+name.size,17);corrupt(42+name.size+13,0x80);corrupt(42+name.size+13+25,255);
    assert(b.erase(b.generation(),1,2)==ProfileResult::Ok&&!b.find(1)&&!b.favorite(4));assert(b.create(b.generation(),name,recipe(4,16),id)==ProfileResult::Ok&&id==9);auto nc=encode(b,c);
    using R=ProfileLibrary::Recovery;
    assert(dest.recover(a.data(),n,c.data(),nc)==R::Second&&dest.generation()==b.generation());
    assert(dest.recover(a.data(),n,c.data(),nc-1)==R::First&&dest.find(1));assert(dest.recover(a.data(),n,a.data(),n)==R::First);
    out=a;out[42]='X';fixCrc(out,n);assert(dest.recover(a.data(),n,out.data(),n)==R::Conflict);assert(dest.recover(nullptr,0,nullptr,0)==R::None&&dest.find(1));
    for(size_t i=0;i<nc;++i)assert(dest.recover(a.data(),n,c.data(),i)==R::First);
    ProfileLibrary full(limits);ProfileName maxName;assert(maxName.assign(longName,96));for(unsigned i=0;i<8;++i)assert(full.create(full.generation(),maxName,recipe(i,16),id)==ProfileResult::Ok);
    auto nf=encode(full,out);assert(nf==ProfileLibrary::MaxLegacyImage);assert(dest.restore(out.data(),nf));assert(encode(dest,c)==nf&&!std::memcmp(out.data(),c.data(),nf));
    std::mt19937 rng(813);for(unsigned i=0;i<1000;++i){ProfileLibrary r(limits);auto p=recipe(rng()%100,1+rng()%16);assert(r.create(0,name,p,id)==ProfileResult::Ok);size_t l=encode(r,a);assert(dest.restore(a.data(),l));assert(encode(dest,c)==l&&!std::memcmp(a.data(),c.data(),l));}
    std::cout<<flips<<" single-bit corruptions, "<<n<<" truncations, "<<nc<<" power-cut prefixes, 1000 recipe image round trips; max image="<<nf<<", bank bytes="<<sizeof(ProfileLibrary)<<".\n";
    integrated();
}
