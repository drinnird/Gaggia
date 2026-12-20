#pragma once
// Native, reviewed recipe records only. Service-owner storage candidate;
// external JSON/import/authentication are separate gates. No flash or GPIO.
#include "LegacyProgram.h"
#include <cstring>
#include <limits>
namespace gaggia::target {
struct ProfileName {
    static constexpr size_t Capacity=96;
    std::array<char,Capacity> bytes{}; uint8_t size=0;
    bool assign(const char* text,size_t n){
        if(!text||!n||n>Capacity)return false;
        // Strict UTF-8; reject controls and bidi overrides, not ordinary Unicode.
        // This is metadata, never a Nextion command or a filesystem path.
        size_t i=0;bool visible=false;
        while(i<n){
            const auto a=static_cast<uint8_t>(text[i++]);uint32_t cp=a,min=0;unsigned more=0;
            if(a>=0xc2&&a<=0xdf){cp=a&31;min=0x80;more=1;}
            else if(a>=0xe0&&a<=0xef){cp=a&15;min=0x800;more=2;}
            else if(a>=0xf0&&a<=0xf4){cp=a&7;min=0x10000;more=3;}
            else if(a>=0x80)return false;
            if(more>n-i)return false;
            for(unsigned j=0;j<more;++j){auto b=static_cast<uint8_t>(text[i++]);if((b&0xc0)!=0x80)return false;cp=(cp<<6)|(b&63);}
            if(cp<min||cp>0x10ffff||(cp>=0xd800&&cp<=0xdfff)||cp<32||(cp>=127&&cp<=159)||(cp>=0x202a&&cp<=0x202e)||(cp>=0x2066&&cp<=0x2069)||cp==0x2028||cp==0x2029)return false;
            visible|=cp!=32;
        }
        if(!visible)return false;
        ProfileName v{};v.size=static_cast<uint8_t>(n);std::memcpy(v.bytes.data(),text,n);*this=v;return true;
    }
};
struct ProfileRecord {uint32_t id=0,revision=0;ProfileName name{};Program program{};};
enum class ProfileResult {Ok,Conflict,Missing,Invalid,Full,Exhausted,Busy};
// Eight resident records are an initial bounded cache, NOT a proposed total
// filesystem library limit. No runtime service or external editor wired yet.
class ProfileLibrary {
public:
    static constexpr size_t Capacity=8,FavoriteCount=5,FactoryCapacity=5,CatalogCapacity=Capacity+FactoryCapacity;
    static constexpr uint32_t FactoryIdBase=0x80000000u;
    static constexpr bool isFactoryId(uint32_t id){return id>FactoryIdBase&&id<=FactoryIdBase+FactoryCapacity;}
    // Factory data has static immutable lifetime (firmware flash). Validate
    // against this owner's existing limits; never write it to the user journal.
    explicit ProfileLibrary(PhaseLimits limits,const ProfileRecord* factory=nullptr,size_t factoryCount=0):limits_(limits){
        if(!factory||factoryCount>FactoryCapacity)return;
        for(size_t i=0;i<factoryCount;++i){const auto& r=factory[i];ProfileName canonical{};
            if(!isFactoryId(r.id)||!r.revision||!canonical.assign(r.name.bytes.data(),r.name.size)||!LegacyProgram::validate(r.program,limits_))return;
            for(size_t j=0;j<i;++j)if(factory[j].id==r.id)return;
        }
        factory_=factory;factoryCount_=factoryCount;
    }
    // Prelaunch only, while the catalog is pristine. All factory recipes must
    // remain representable; never relax or change limits from a request.
    bool configureLimits(PhaseLimits limits){
        if(generation_||count_||nextId_!=1)return false;
        for(size_t i=0;i<factoryCount_;++i)if(!LegacyProgram::validate(factory_[i].program,limits))return false;
        limits_=limits;return true;
    }
    uint32_t generation()const{return generation_;}
    size_t count()const{return count_;}
    const ProfileRecord* at(size_t i)const{return i<count_?&records_[i]:nullptr;}
    size_t factoryCount()const{return factoryCount_;}
    size_t catalogCount()const{return factoryCount_+count_;}
    const ProfileRecord* catalogAt(size_t i)const{return i<factoryCount_?&factory_[i]:at(i-factoryCount_);}
    const ProfileRecord* find(uint32_t id)const{for(size_t i=0;i<factoryCount_;++i)if(factory_[i].id==id)return &factory_[i];for(size_t i=0;i<count_;++i)if(records_[i].id==id)return &records_[i];return nullptr;}
    uint32_t favorite(size_t slot)const{return slot<FavoriteCount?favorites_[slot]:0;}
    ProfileResult create(uint32_t expected,const ProfileName& name,const Program& program,uint32_t& id){
        id=0;if(expected!=generation_)return ProfileResult::Conflict;
        if(count_==Capacity)return ProfileResult::Full;
        if(nextId_==UINT32_MAX||(factoryCount_&&nextId_>=FactoryIdBase)||generation_==UINT32_MAX)return ProfileResult::Exhausted;
        ProfileName canonical{};if(!canonical.assign(name.bytes.data(),name.size)||!LegacyProgram::validate(program,limits_))return ProfileResult::Invalid;
        auto& r=records_[count_++];r.id=nextId_;r.revision=1;r.name=canonical;r.program=program;id=nextId_++;++generation_;return ProfileResult::Ok;
    }
    ProfileResult replace(uint32_t expected,uint32_t id,uint32_t revision,const ProfileName& name,const Program& program){
        if(expected!=generation_)return ProfileResult::Conflict;
        if(factoryCount_&&isFactoryId(id))return ProfileResult::Invalid;
        for(size_t i=0;i<count_;++i)if(records_[i].id==id){
            if(records_[i].revision!=revision)return ProfileResult::Conflict;
            if(revision==UINT32_MAX||generation_==UINT32_MAX)return ProfileResult::Exhausted;
            ProfileName canonical{};if(!canonical.assign(name.bytes.data(),name.size)||!LegacyProgram::validate(program,limits_))return ProfileResult::Invalid;
            auto& r=records_[i];r.name=canonical;r.program=program;++r.revision;++generation_;return ProfileResult::Ok;
        }
        return ProfileResult::Missing;
    }
    ProfileResult erase(uint32_t expected,uint32_t id,uint32_t revision){
        if(expected!=generation_)return ProfileResult::Conflict;
        if(factoryCount_&&isFactoryId(id))return ProfileResult::Invalid;
        for(size_t i=0;i<count_;++i)if(records_[i].id==id){
            if(records_[i].revision!=revision)return ProfileResult::Conflict;
            if(generation_==UINT32_MAX)return ProfileResult::Exhausted;
            for(size_t j=i+1;j<count_;++j)records_[j-1]=records_[j];
            records_[--count_]={};for(auto& f:favorites_)if(f==id)f=0;
            ++generation_;return ProfileResult::Ok;
        }
        return ProfileResult::Missing;
    }
    ProfileResult setFavorite(uint32_t expected,size_t slot,uint32_t id){
        if(expected!=generation_)return ProfileResult::Conflict;
        if(slot>=FavoriteCount)return ProfileResult::Invalid;
        if(factoryCount_&&isFactoryId(id))return ProfileResult::Invalid; // legacy favorite journal stores user IDs only
        if(id&&!find(id))return ProfileResult::Missing;
        if(favorites_[slot]==id)return ProfileResult::Ok;
        if(generation_==UINT32_MAX)return ProfileResult::Exhausted;
        // One identity per favorite slot. Moving an item clears its old slot.
        if(id)for(auto& f:favorites_)if(f==id)f=0;
        favorites_[slot]=id;++generation_;return ProfileResult::Ok;
    }
    // Explicit selection by the trusted machine owner only. Caller must
    // serialize service data transfer; this is NOT a concurrent API.
    // MachineShadow::load copies the program and enforces its own state gates.
    template<class Machine> ProfileResult select(uint32_t id,uint32_t revision,Machine& machine)const{
        auto r=find(id);if(!r)return ProfileResult::Missing;
        if(r->revision!=revision)return ProfileResult::Conflict;
        return machine.load(r->program)?ProfileResult::Ok:ProfileResult::Busy;
    }
    // Canonical little-endian image, no struct padding, native bools or
    // architecture-dependent size_t. CRC detects damage, NOT malicious edits.
    // Stable, disjoint encoded bytes permit transactional two-pass recovery.
    static constexpr size_t MaxLegacyImage=33+Capacity*(9+ProfileName::Capacity+13+Program::Capacity*58)+4;
    static constexpr size_t MaxV2Image=33+Capacity*(9+ProfileName::Capacity+17+Program::Capacity*62)+4;
    static constexpr size_t MaxImage=MaxV2Image+Capacity*25;
    bool encode(uint8_t* out,size_t cap,size_t& size)const{
        size=0;if(!out||cap<4)return false;
        bool v2=false,v3=false;for(size_t i=0;i<count_;++i){v2|=hasTemperatureOverrides(records_[i].program);v3|=records_[i].program.adaptive.enabled();}v2|=v3;
        Writer w{out,cap-4};w.u32(v3?0x334c5047u:v2?0x324c5047u:0x314c5047u);w.u32(generation_);w.u32(nextId_);w.u8(static_cast<uint8_t>(count_));
        for(auto f:favorites_)w.u32(f);
        for(size_t i=0;i<count_;++i){const auto& r=records_[i];w.u32(r.id);w.u32(r.revision);w.u8(r.name.size);w.raw(r.name.bytes.data(),r.name.size);writeProgram(w,r.program,v2,v3);}
        if(!w.ok)return false;
        uint32_t crc=checksum(out,w.pos);Writer tail{out+w.pos,cap-w.pos};tail.u32(crc);if(!tail.ok)return false;
        size=w.pos+4;return true;
    }
    // Both passes operate on the same immutable, disjoint, service-owned image.
    // The validation pass touches no live data. Materialization uses the exact
    // same field decoder and cannot fail for that already validated image.
    // No other owner may read/write this bank or image during restore.
    bool restore(const uint8_t* in,size_t n){
        if(overlaps(in,n))return false;
        uint32_t generation=0;
        if(!parseImage(in,n,generation,nullptr))return false;
        return parseImage(in,n,generation,this);
    }
    bool inspectImage(const uint8_t* in,size_t n,uint32_t& generation)const{
        return parseImage(in,n,generation,nullptr);
    }
    enum class Recovery {None,First,Second,Conflict};
    // Boot-only A/B selection; no full scratch bank.
    Recovery recover(const uint8_t* a,size_t na,const uint8_t* b,size_t nb){
        uint32_t ga=0,gb=0;
        const bool va=!overlaps(a,na)&&inspectImage(a,na,ga),vb=!overlaps(b,nb)&&inspectImage(b,nb,gb);
        if(!va&&!vb)return Recovery::None;
        if(va&&vb&&ga==gb&&(na!=nb||std::memcmp(a,b,na)))return Recovery::Conflict;
        if(va&&(!vb||ga>=gb))return restore(a,na)?Recovery::First:Recovery::None;
        return restore(b,nb)?Recovery::Second:Recovery::None;
    }
    // Same IEEE CRC-32 polynomial, two nibble steps instead of eight bit steps.
    // 64 bytes of constant data; no dynamic table initialization.
    static uint32_t checksum(const uint8_t* p,size_t n){
        static constexpr uint32_t table[]={0x00000000u,0x1db71064u,0x3b6e20c8u,0x26d930acu,0x76dc4190u,0x6b6b51f4u,0x4db26158u,0x5005713cu,0xedb88320u,0xf00f9344u,0xd6d6a3e8u,0xcb61b38cu,0x9b64c2b0u,0x86d3d2d4u,0xa00ae278u,0xbdbdf21cu};
        uint32_t crc=~uint32_t(0);for(size_t i=0;i<n;++i){crc^=p[i];crc=(crc>>4)^table[crc&15u];crc=(crc>>4)^table[crc&15u];}return ~crc;
    }
private:
    static_assert(sizeof(float)==4&&std::numeric_limits<float>::is_iec559,"IEEE binary32 required");
    bool overlaps(const uint8_t* in,size_t n)const{
        if(!in||!n)return false;
        const auto a=reinterpret_cast<uintptr_t>(in),b=reinterpret_cast<uintptr_t>(this);
        return a<=b?b-a<n:a-b<sizeof(*this);
    }
    bool parseImage(const uint8_t* in,size_t n,uint32_t& generation,ProfileLibrary* dest)const{
        if(!in||n<37||n>MaxImage)return false;
        // Materialization is private and reached only after complete validation
        // of the same stable bytes. Avoid a second CRC pass in that case.
        if(!dest){Reader crc{in+n-4,4};if(crc.u32()!=checksum(in,n-4))return false;}
        Reader r{in,n-4};const auto magic=r.u32();const bool v3=magic==0x334c5047u,v2=v3||magic==0x324c5047u;if(!v2&&magic!=0x314c5047u)return false;
        const uint32_t gen=r.u32(),nextId=r.u32();const size_t count=r.u8();
        if(count>Capacity||!nextId||(factoryCount_&&nextId>FactoryIdBase)||nextId>uint64_t(gen)+1)return false;
        std::array<uint32_t,FavoriteCount> favorites{};for(auto& f:favorites)f=r.u32();
        std::array<uint32_t,Capacity> ids{};uint32_t lastId=0;bool anyTemperature=false,anyAdaptive=false;
        for(size_t i=0;i<count;++i){
            ProfileRecord p{};p.id=r.u32();p.revision=r.u32();const size_t len=r.u8();
            if(!r.ok||len>ProfileName::Capacity||len>r.remaining()||!p.name.assign(reinterpret_cast<const char*>(r.data+r.pos),len))return false;
            r.pos+=len;readProgram(r,p.program,v2,v3);
            if(!r.ok||p.id<=lastId||p.id>=nextId||!p.revision||p.revision>gen||!LegacyProgram::validate(p.program,limits_))return false;
            anyTemperature|=hasTemperatureOverrides(p.program);anyAdaptive|=p.program.adaptive.enabled();lastId=p.id;ids[i]=p.id;
            if(dest)dest->records_[i]=p;
        }
        for(size_t i=0;i<FavoriteCount;++i){auto f=favorites[i];if(!f)continue;bool found=false;for(size_t j=0;j<count;++j)found|=ids[j]==f;if(!found)return false;for(size_t j=0;j<i;++j)if(favorites[j]==f)return false;}
        if(!r.ok||r.remaining()||(v3?!anyAdaptive:(v2&&!anyTemperature)))return false;
        if(dest){for(size_t i=count;i<Capacity;++i)dest->records_[i]={};dest->favorites_=favorites;dest->count_=count;dest->generation_=gen;dest->nextId_=nextId;}
        generation=gen;return true;
    }
    struct Writer{
        uint8_t* data;size_t cap,pos=0;bool ok=true;
        void u8(uint8_t x){if(!ok||pos>=cap){ok=false;return;}data[pos++]=x;}
        void u32(uint32_t x){for(unsigned i=0;i<4;++i)u8(static_cast<uint8_t>(x>>(8*i)));}
        void f32(float x){uint32_t v;std::memcpy(&v,&x,4);u32(v);}
        void time(int32_t t){u32(t==-1?UINT32_MAX:static_cast<uint32_t>(t));}
        void raw(const char* x,size_t n){if(!ok||n>cap-pos){ok=false;return;}std::memcpy(data+pos,x,n);pos+=n;}
    };
    struct Reader{
        const uint8_t* data;size_t cap,pos=0;bool ok=true;
        size_t remaining()const{return cap-pos;}
        uint8_t u8(){if(!ok||pos>=cap){ok=false;return 0;}return data[pos++];}
        uint32_t u32(){uint32_t x=0;for(unsigned i=0;i<4;++i)x|=uint32_t(u8())<<(8*i);return x;}
        float f32(){uint32_t v=u32();float x;std::memcpy(&x,&v,4);return x;}
        int32_t time(){auto t=u32();if(t==UINT32_MAX)return -1;if(t>INT32_MAX){ok=false;return -1;}return static_cast<int32_t>(t);}
    };
    static void writeProgram(Writer& w,const Program& p,bool v2,bool v3){
        w.u8(static_cast<uint8_t>(p.count));w.time(p.stop.timeMs);w.f32(p.stop.weight);w.f32(p.stop.water);if(v2)w.f32(p.temperatureC);
        if(v3){const auto& a=p.adaptive;w.u8(a.enabled()?1:0);if(a.enabled()){w.u8(a.learning);w.u8(a.minSamples);w.u8(uint8_t(a.spacingMs));w.u8(uint8_t(a.spacingMs>>8));w.u32(a.windowMs);w.f32(a.minFlow);w.f32(a.maxFlow);w.f32(a.maxSpread);w.f32(a.slewPerSecond);}}
        for(size_t i=0;i<p.count;++i){const auto& x=p.phases[i];const auto& m=x.meta;const auto& s=x.stop;
            w.u8(uint8_t(m.pressureMode)|(uint8_t(m.preinfusionFinished)<<1)|(uint8_t(m.soakEnabled)<<2)|(uint8_t(m.reduceRisingFlow)<<3));
            w.f32(m.preinfusionTarget);w.f32(m.multiFlowStart);w.f32(m.transitionFlowStart);w.f32(x.start);w.f32(x.end);w.f32(x.restriction);w.u8(static_cast<uint8_t>(x.curve));w.u32(x.transitionMs);
            w.time(s.timeMs);w.f32(s.pressureAbove);w.f32(s.pressureBelow);w.f32(s.flowAbove);w.f32(s.flowBelow);w.f32(s.weight);w.f32(s.water);if(v2)w.f32(x.temperatureC);
        }
    }
    static void readProgram(Reader& r,Program& p,bool v2,bool v3){
        p.count=r.u8();p.stop.timeMs=r.time();p.stop.weight=r.f32();p.stop.water=r.f32();if(v2)p.temperatureC=r.f32();
        if(v3){const auto flag=r.u8();if(flag>1){r.ok=false;return;}if(flag){auto& a=p.adaptive;a.learning=r.u8();a.minSamples=r.u8();a.spacingMs=r.u8();a.spacingMs|=uint16_t(r.u8())<<8;a.windowMs=r.u32();a.minFlow=r.f32();a.maxFlow=r.f32();a.maxSpread=r.f32();a.slewPerSecond=r.f32();if(!a.enabled()){r.ok=false;return;}}}
        if(!p.count||p.count>Program::Capacity){r.ok=false;return;}
        for(size_t i=0;i<p.count;++i){auto& x=p.phases[i];auto& m=x.meta;auto& s=x.stop;auto bits=r.u8();if(bits&0xf0){r.ok=false;return;}
            m.pressureMode=bits&1;m.preinfusionFinished=bits&2;m.soakEnabled=bits&4;m.reduceRisingFlow=bits&8;
            m.preinfusionTarget=r.f32();m.multiFlowStart=r.f32();m.transitionFlowStart=r.f32();x.start=r.f32();x.end=r.f32();x.restriction=r.f32();auto c=r.u8();if(c>unsigned(Curve::Instant)){r.ok=false;return;}x.curve=static_cast<Curve>(c);x.transitionMs=r.u32();
            s.timeMs=r.time();s.pressureAbove=r.f32();s.pressureBelow=r.f32();s.flowAbove=r.f32();s.flowBelow=r.f32();s.weight=r.f32();s.water=r.f32();if(v2)x.temperatureC=r.f32();
        }
    }
    PhaseLimits limits_;const ProfileRecord* factory_=nullptr;size_t factoryCount_=0;std::array<ProfileRecord,Capacity> records_{};std::array<uint32_t,FavoriteCount> favorites_{};size_t count_=0;uint32_t generation_=0,nextId_=1;
};
}
