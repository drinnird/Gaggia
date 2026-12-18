#pragma once
// Native v1/v2/v3 recipe interchange. Bounded schema parser, no dynamic memory,
// no GPIO, no I/O, no implicit selection. Service-owner only. Not Gen3 JSON.
#include "ProfileLibrary.h"
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <initializer_list>
namespace gaggia::target {
struct NativeRecipe {ProfileName name{}; Program program{};};
enum class NativeJsonResult {Ok, Invalid, TooLarge, NoSpace};
class NativeProfileJson {
public:
    static constexpr size_t MaxBytes=16384;
    // Response-only bound: escaped name, header/global fields, 13 floats
    // (including phase temperature), 3 integers, booleans and punctuation per
    // phase. %.17g of finite binary32 fits 26 bytes (sign, 17 digits, decimal, exponent; fixed notation uses at most four leading zeros); int64 text fits 21.
    static constexpr size_t MaxEncodedBytes=640+2*ProfileName::Capacity+Program::Capacity*(13*26+3*21+128);
    // Output remains unchanged on rejection. Caller supplies the machine's
    // reviewed recipe limits; these are not independent hardware limits.
    static NativeJsonResult decode(const char* text,size_t length,PhaseLimits limits,NativeRecipe& out){
        if(length>MaxBytes)return NativeJsonResult::TooLarge;
        if(!text||!length)return NativeJsonResult::Invalid;
        Reader r{text,length};NativeRecipe v{};
        if(!r.take('{'))return NativeJsonResult::Invalid;
        unsigned seen=0,version=0;size_t temperatureCount=0;
        for(unsigned i=0;;++i){
            if(i&&r.take('}'))break;
            if(i>=7)return NativeJsonResult::Invalid;
            if(i&&!r.take(','))return NativeJsonResult::Invalid;
            const int k=r.key({"format","name","stop","phases","temperature_c","phase_temperatures_c","adaptive"});
            if(k<0||(seen&(1u<<k))||!r.take(':'))return NativeJsonResult::Invalid;
            seen|=1u<<k;
            switch(k){
            case 0: {const int k=r.key({"gaggia-native-v1","gaggia-native-v2","gaggia-native-v3"});if(k<0)return NativeJsonResult::Invalid;version=unsigned(k+1);break;}
            case 1: {char b[ProfileName::Capacity];size_t n=0;if(!r.string(b,sizeof b,n)||!v.name.assign(b,n))return NativeJsonResult::Invalid;break;}
            case 2: if(!global(r,v.program.stop,limits))return NativeJsonResult::Invalid;break;
            case 3: if(!phases(r,v.program,limits))return NativeJsonResult::Invalid;break;
            case 4: if(!r.number(v.program.temperatureC,limits.temperatureMax))return NativeJsonResult::Invalid;break;
            case 5:
                if(!r.take('['))return NativeJsonResult::Invalid;
                do{if(temperatureCount==Program::Capacity||!r.number(v.program.phases[temperatureCount++].temperatureC,limits.temperatureMax))return NativeJsonResult::Invalid;}while(r.take(','));
                if(!r.take(']'))return NativeJsonResult::Invalid;
                break;
            case 6: {auto& a=v.program.adaptive;int64_t learning,samples,spacing,window;
                if(!r.take('[')||!r.integer(learning,0,Program::Capacity-2)||!r.take(',')||!r.integer(samples,3,16)||!r.take(',')||!r.integer(spacing,1,UINT16_MAX)||!r.take(',')||!r.integer(window,1,limits.timeMs)||!r.take(',')||!r.number(a.minFlow,limits.flow,false)||!r.take(',')||!r.number(a.maxFlow,limits.flow,false)||!r.take(',')||!r.number(a.maxSpread,limits.flow,false)||!r.take(',')||!r.number(a.slewPerSecond,limits.flow,false)||!r.take(']'))return NativeJsonResult::Invalid;
                a.learning=uint8_t(learning);a.minSamples=uint8_t(samples);a.spacingMs=uint16_t(spacing);a.windowMs=uint32_t(window);break;}
            default:return NativeJsonResult::Invalid;
            }
        }
        if(!r.done()||!((version==1&&seen==15)||(version==2&&seen==63&&temperatureCount==v.program.count&&hasTemperatureOverrides(v.program))||(version==3&&seen==127&&temperatureCount==v.program.count&&v.program.adaptive.enabled()))||!LegacyProgram::validate(v.program,limits))return NativeJsonResult::Invalid;
        out=v;return NativeJsonResult::Ok;
    }
    // Complete JSON or failure (length=0); buffer need not be NUL terminated.
    static NativeJsonResult encode(const NativeRecipe& v,PhaseLimits limits,char* text,size_t cap,size_t& length){
        return encode(v.name,v.program,limits,text,cap,length);
    }
    // Immutable service-owned recipe: no complete Program copy.
    static NativeJsonResult encode(const ProfileName& sourceName,const Program& program,PhaseLimits limits,char* text,size_t cap,size_t& length){
        length=0;ProfileName name;
        if(!name.assign(sourceName.bytes.data(),sourceName.size)||!LegacyProgram::validate(program,limits))return NativeJsonResult::Invalid;
        if(!text)return NativeJsonResult::NoSpace;
        const bool v3=program.adaptive.enabled(),v2=v3||hasTemperatureOverrides(program);
        Writer w{text,cap<MaxBytes?cap:MaxBytes};w.put(v3?"{\"format\":\"gaggia-native-v3\",\"name\":" : v2?"{\"format\":\"gaggia-native-v2\",\"name\":" : "{\"format\":\"gaggia-native-v1\",\"name\":");w.string(name);w.put(",\"stop\":[");
        w.integer(program.stop.timeMs);w.comma();w.number(program.stop.weight);w.comma();w.number(program.stop.water);w.put("],\"phases\":[");
        for(size_t i=0;i<program.count;++i){if(i)w.comma();const auto& x=program.phases[i];const auto& m=x.meta;const auto& s=x.stop;
            w.put("{\"predictive\":[");w.boolean(m.pressureMode);w.comma();w.boolean(m.preinfusionFinished);w.comma();w.boolean(m.soakEnabled);w.comma();w.boolean(m.reduceRisingFlow);w.comma();w.number(m.preinfusionTarget);w.comma();w.number(m.multiFlowStart);w.comma();w.number(m.transitionFlowStart);
            w.put("],\"target\":[");w.number(x.start);w.comma();w.number(x.end);w.comma();w.number(x.restriction);w.comma();w.integer(unsigned(x.curve));w.comma();w.integer(x.transitionMs);
            w.put("],\"stop\":[");w.integer(s.timeMs);w.comma();w.number(s.pressureAbove);w.comma();w.number(s.pressureBelow);w.comma();w.number(s.flowAbove);w.comma();w.number(s.flowBelow);w.comma();w.number(s.weight);w.comma();w.number(s.water);w.put("]}");
        }
        w.ch(']');if(v2){w.put(",\"temperature_c\":");w.number(program.temperatureC);w.put(",\"phase_temperatures_c\":[");for(size_t i=0;i<program.count;++i){if(i)w.comma();w.number(program.phases[i].temperatureC);}w.ch(']');}if(v3){const auto& a=program.adaptive;w.put(",\"adaptive\":[");w.integer(a.learning);w.comma();w.integer(a.minSamples);w.comma();w.integer(a.spacingMs);w.comma();w.integer(a.windowMs);w.comma();w.number(a.minFlow);w.comma();w.number(a.maxFlow);w.comma();w.number(a.maxSpread);w.comma();w.number(a.slewPerSecond);w.ch(']');}w.ch('}');if(!w.ok)return NativeJsonResult::NoSpace;
        length=w.pos;return NativeJsonResult::Ok;
    }
private:
    friend class Gen3ProfilePreview;
    friend class Gen3Compatibility;
    struct Reader{
        const char* p;size_t n,pos=0;
        void ws(){while(pos<n&&(p[pos]==' '||p[pos]=='\t'||p[pos]=='\r'||p[pos]=='\n'))++pos;}
        bool take(char c){ws();if(pos==n||p[pos]!=c)return false;++pos;return true;}
        bool done(){ws();return pos==n;}
        bool raw(const char* s){ws();const auto k=std::strlen(s);if(k>n-pos||std::memcmp(p+pos,s,k))return false;pos+=k;return true;}
        bool boolean(bool& out){if(raw("true")){out=true;return true;}if(raw("false")){out=false;return true;}return false;}
        static int hex(char c){if(c>='0'&&c<='9')return c-'0';if(c>='a'&&c<='f')return c-'a'+10;if(c>='A'&&c<='F')return c-'A'+10;return -1;}
        bool code(uint32_t& cp){cp=0;for(unsigned i=0;i<4;++i){if(pos==n)return false;const int v=hex(p[pos++]);if(v<0)return false;cp=cp*16+unsigned(v);}return true;}
        bool string(char* out,size_t cap,size_t& used){
            used=0;if(!take('"'))return false;
            auto emit=[&](unsigned char c){if(used==cap)return false;out[used++]=static_cast<char>(c);return true;};
            while(pos<n){unsigned char c=p[pos++];if(c=='"')return true;if(c<32)return false;
                if(c!='\\'){if(!emit(c))return false;continue;}if(pos==n)return false;c=p[pos++];
                if(c=='"'||c=='\\'||c=='/'){if(!emit(c))return false;continue;}
                // Profile names and all schema strings reject control characters.
                if(c!='u')return false;
                uint32_t cp;if(!code(cp))return false;
                if(cp>=0xd800&&cp<=0xdbff){uint32_t low;if(n-pos<2||p[pos]!='\\'||p[pos+1]!='u')return false;pos+=2;if(!code(low)||low<0xdc00||low>0xdfff)return false;cp=0x10000+((cp-0xd800)<<10)+(low-0xdc00);}
                else if(cp>=0xdc00&&cp<=0xdfff)return false;
                if(cp<32)return false;
                if(cp<0x80){if(!emit(cp))return false;}
                else if(cp<0x800){if(!emit(0xc0|(cp>>6))||!emit(0x80|(cp&63)))return false;}
                else if(cp<0x10000){if(!emit(0xe0|(cp>>12))||!emit(0x80|((cp>>6)&63))||!emit(0x80|(cp&63)))return false;}
                else if(!emit(0xf0|(cp>>18))||!emit(0x80|((cp>>12)&63))||!emit(0x80|((cp>>6)&63))||!emit(0x80|(cp&63)))return false;
            }return false;
        }
        int key(std::initializer_list<const char*> keys){char b[32];size_t k=0;if(!string(b,sizeof b,k))return -1;int i=0;for(auto s:keys){if(k==std::strlen(s)&&!std::memcmp(b,s,k))return i;++i;}return -1;}
        static bool digit(char c){return c>='0'&&c<='9';}
        template<size_t N> bool token(char (&b)[N],bool integer){
            ws();const auto start=pos;if(pos<n&&p[pos]=='-')++pos;
            if(pos==n||!digit(p[pos]))return false;
            if(p[pos]=='0')++pos;else while(pos<n&&digit(p[pos]))++pos;
            if(!integer&&pos<n&&p[pos]=='.'){++pos;const auto a=pos;while(pos<n&&digit(p[pos]))++pos;if(a==pos)return false;}
            if(!integer&&pos<n&&(p[pos]=='e'||p[pos]=='E')){++pos;if(pos<n&&(p[pos]=='+'||p[pos]=='-'))++pos;const auto a=pos;while(pos<n&&digit(p[pos]))++pos;if(a==pos)return false;}
            const auto len=pos-start;if(len>=sizeof b)return false;std::memcpy(b,p+start,len);b[len]=0;return true;
        }
        bool integer(int64_t& v,int64_t lo,int64_t hi){char b[64];if(!token(b,true))return false;char* end=nullptr;errno=0;const auto t=std::strtoll(b,&end,10);if(errno||*end||t<lo||t>hi)return false;v=t;return true;}
        bool time(int32_t& v,uint32_t bound){int64_t t;if(!integer(t,-1,std::min<uint32_t>(bound,INT32_MAX)))return false;v=static_cast<int32_t>(t);return true;}
        bool number(float& v,float bound,bool sentinel=true){
            char b[64];if(!token(b,false))return false;
            if(b[0]=='-'){if(sentinel&&!std::strcmp(b,"-1")){v=-1;return true;}if(std::strcmp(b,"-0"))return false;}
            char* end=nullptr;errno=0;const double d=std::strtod(b,&end);
            if(errno||*end||!std::isfinite(d)||d<0||d>static_cast<double>(bound))return false;
            const float f=static_cast<float>(d);
            if(!std::isfinite(f)||(d!=0&&(f==0||std::fpclassify(f)==FP_SUBNORMAL)))return false;
            // A zero exponent result must actually have a zero significand.
            if(d==0)for(const char* q=b;*q&&*q!='e'&&*q!='E';++q)if(*q>='1'&&*q<='9')return false;
            v=f==0?0:f;return true;
        }
    };
    struct Writer{
        char* p;size_t cap,pos=0;bool ok=true;
        void ch(char c){if(!ok||pos>=cap){ok=false;return;}p[pos++]=c;}
        void put(const char* s){while(*s&&ok)ch(*s++);}
        void comma(){ch(',');}
        void boolean(bool b){put(b?"true":"false");}
        void integer(int64_t x){char b[32];int n=std::snprintf(b,sizeof b,"%lld",static_cast<long long>(x));if(n<0||size_t(n)>=sizeof b){ok=false;return;}put(b);}
        void number(float x){if(!std::isfinite(x)||std::fpclassify(x)==FP_SUBNORMAL){ok=false;return;}char b[64];int n=std::snprintf(b,sizeof b,"%.17g",static_cast<double>(x==0?0:x));if(n<0||size_t(n)>=sizeof b){ok=false;return;}for(int i=0;i<n;++i)if(b[i]==','){ok=false;return;}put(b);}
        void string(const ProfileName& name){ch('"');for(size_t i=0;i<name.size;++i){char c=name.bytes[i];if(c=='"'||c=='\\')ch('\\');ch(c);}ch('"');}
    };
    static bool global(Reader& r,GlobalStops& s,PhaseLimits l){return r.take('[')&&r.time(s.timeMs,l.timeMs)&&r.take(',')&&r.number(s.weight,l.weight)&&r.take(',')&&r.number(s.water,l.water)&&r.take(']');}
    static bool phase(Reader& r,PhaseSpec& x,PhaseLimits l){
        if(!r.take('{'))return false;
        // Target may precede predictive metadata. First parse against the
        // larger of the two dimension limits; final LegacyProgram validates mode.
        const float bound=std::max(l.pressure,l.flow);unsigned seen=0;
        for(unsigned i=0;i<3;++i){if(i&&!r.take(','))return false;int k=r.key({"predictive","target","stop"});if(k<0||(seen&(1u<<k))||!r.take(':')||!r.take('['))return false;seen|=1u<<k;
            auto& m=x.meta;auto& s=x.stop;
            if(k==0){if(!r.boolean(m.pressureMode)||!r.take(',')||!r.boolean(m.preinfusionFinished)||!r.take(',')||!r.boolean(m.soakEnabled)||!r.take(',')||!r.boolean(m.reduceRisingFlow)||!r.take(',')||!r.number(m.preinfusionTarget,l.pressure,false)||!r.take(',')||!r.number(m.multiFlowStart,l.pressure,false)||!r.take(',')||!r.number(m.transitionFlowStart,l.pressure,false))return false;}
            else if(k==1){int64_t curve,ms;if(!r.number(x.start,bound)||!r.take(',')||!r.number(x.end,bound)||!r.take(',')||!r.number(x.restriction,bound)||!r.take(',')||!r.integer(curve,0,unsigned(Curve::Instant))||!r.take(',')||!r.integer(ms,0,l.timeMs))return false;x.curve=static_cast<Curve>(curve);x.transitionMs=static_cast<uint32_t>(ms);}
            else if(!r.time(s.timeMs,l.timeMs)||!r.take(',')||!r.number(s.pressureAbove,l.pressure)||!r.take(',')||!r.number(s.pressureBelow,l.pressure)||!r.take(',')||!r.number(s.flowAbove,l.flow)||!r.take(',')||!r.number(s.flowBelow,l.flow)||!r.take(',')||!r.number(s.weight,l.weight)||!r.take(',')||!r.number(s.water,l.water))return false;
            if(!r.take(']'))return false;
        }return r.take('}');
    }
    static bool phases(Reader& r,Program& p,PhaseLimits l){if(!r.take('['))return false;do{if(p.count==p.Capacity||!phase(r,p.phases[p.count],l))return false;++p.count;}while(r.take(','));return r.take(']');}
};
// Trusted service-owner operation, explicitly separate from decode and select.
// An imported file cannot provide a local id/revision or initiate extraction.
inline ProfileResult insertNativeRecipe(ProfileLibrary& bank,uint32_t expected,const NativeRecipe& v,uint32_t& id){return bank.create(expected,v.name,v.program,id);}
}
