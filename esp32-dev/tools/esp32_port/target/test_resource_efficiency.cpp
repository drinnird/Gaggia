#include "ProfileJournal.h"
#include <cassert>
#include <iostream>
#include <random>
using namespace gaggia::target;
constexpr PhaseLimits limits{12,12,100,200,180000,85,98};
using Image=std::array<uint8_t,ProfileLibrary::MaxImage>;
static uint32_t referenceCrc(const uint8_t* p,size_t n){uint32_t crc=~uint32_t(0);for(size_t i=0;i<n;++i){crc^=p[i];for(unsigned b=0;b<8;++b)crc=(crc>>1)^(0xedb88320u&uint32_t(0u-(crc&1u)));}return ~crc;}
static uint64_t digest=14695981039346656037ULL;
static void mix(uint8_t x){digest=(digest^x)*1099511628211ULL;}
static void mixImage(const Image& a,size_t n){for(size_t i=0;i<n;++i)mix(a[i]);}
static size_t image(const ProfileLibrary& b,Image& a){size_t n=0;assert(b.encode(a.data(),a.size(),n));return n;}
static void fixCrc(Image& a,size_t n){const auto c=referenceCrc(a.data(),n-4);for(unsigned i=0;i<4;++i)a[n-4+i]=uint8_t(c>>(i*8));}
static void add(ProfileLibrary& b,unsigned seed,bool v2){ProfileName name;assert(name.assign("Audit espresso",14));Program p{};p.count=1+seed%16;p.stop={30000,36,99};if(v2)p.temperatureC=93.5f;for(size_t i=0;i<p.count;++i){auto& x=p.phases[i];x.end=float(1+(seed+i)%8);x.stop.timeMs=1000+int(i);if(v2&&i%2)x.temperatureC=94.5f;}uint32_t id=0;assert(b.create(b.generation(),name,p,id)==ProfileResult::Ok);}
static bool restore(ProfileLibrary& b,const uint8_t* p,size_t n){
#ifdef WP44_REFERENCE
    ProfileLibrary scratch(limits);return b.restore(p,n,scratch);
#else
    uint32_t g=0;const auto old=b.generation();const auto count=b.count();bool inspected=b.inspectImage(p,n,g);assert(b.generation()==old&&b.count()==count);bool result=b.restore(p,n);assert(result==inspected);if(result)assert(b.generation()==g);return result;
#endif
}
int main(){
    std::mt19937 rng(450044);Image original{},altered{},after{},previous{};
    for(size_t n=0;n<=ProfileLibrary::MaxV2Image;++n){if(n)original[n-1]=uint8_t(rng());assert(ProfileLibrary::checksum(original.data(),n)==referenceCrc(original.data(),n));}
    unsigned accepted=0,rejected=0;
    for(unsigned version=0;version<2;++version){
        ProfileLibrary bank(limits),live(limits);add(live,2,false);
        for(unsigned i=0;i<8;++i)add(bank,i+8,version!=0);
        assert(bank.setFavorite(bank.generation(),0,8)==ProfileResult::Ok);
        assert(bank.setFavorite(bank.generation(),4,1)==ProfileResult::Ok);
        const size_t n=image(bank,original);assert(restore(live,original.data(),n));
        for(unsigned i=0;i<5000;++i){
            const size_t pn=image(live,previous);altered=original;
            size_t candidate=n;
            if(i%5==0)candidate=rng()%n;
            else{for(unsigned j=0;j<1+i%3;++j)altered[rng()%(n-4)]^=uint8_t(1u<<(rng()%8));if(i%5!=1)fixCrc(altered,n);}
            const bool ok=restore(live,altered.data(),candidate);mix(uint8_t(ok));const size_t result=image(live,after);mixImage(after,result);
            if(ok){++accepted;assert(result==candidate&&!std::memcmp(after.data(),altered.data(),result));}
            else{++rejected;assert(result==pn&&!std::memcmp(after.data(),previous.data(),pn));}
        }
    }
#ifndef WP44_REFERENCE
    static_assert(sizeof(ProfileJournal)<=ProfileLibrary::MaxImage+64,"Duplicate bank must not return");
    // Golden digest independently generated from the actual WP44 implementation.
    assert(accepted==1168&&rejected==8832&&digest==0x716218e18830cb2dULL);
#endif
    std::cout<<"CRC equivalent for "<<ProfileLibrary::MaxV2Image+1<<" lengths; 10000 corpus cases ("<<accepted<<" accepted, "<<rejected<<" rejected), digest="<<std::hex<<digest<<std::dec<<"\n";
    std::cout<<"Host ABI: profile bank="<<sizeof(ProfileLibrary)<<", journal="<<sizeof(ProfileJournal)<<", program="<<sizeof(Program)<<", record="<<sizeof(ProfileRecord)<<" bytes.\n";
}
