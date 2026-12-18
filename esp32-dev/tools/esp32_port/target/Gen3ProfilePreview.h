#pragma once
// Read-only Gen3 wire preview. No Program, conversion, storage, machine or
// actuator API. Offsets refer to the exact caller-owned immutable input bytes.
// This is structural validation, NOT screening or permission to execute.
#include "NativeProfileJson.h"
namespace gaggia::target {
struct Gen3Span {uint16_t offset=0;uint8_t length=0;bool present()const{return length!=0;}};
// Names can be 128 decoded UTF-8 bytes, and their escaped token can be longer.
struct Gen3Text {uint16_t offset=0,length=0;bool present()const{return length!=0;}};
struct Gen3Number {Gen3Span wire{};bool positive=false;};
enum class Gen3Type:uint8_t {Flow,Pressure,Manual};
enum class Gen3Curve:uint8_t {Instant,Linear,EaseIn,EaseOut,EaseInOut};
enum Gen3Issue:uint16_t {Gen3Manual=1,Gen3Skip=2,Gen3Temperature=4,Gen3Volume=8,Gen3RampDuration=16,Gen3RampStart=32,Gen3NoStop=64,Gen3Weight=128,Gen3GlobalManual=256};
struct Gen3Phase {
    Gen3Text name{};Gen3Type type=Gen3Type::Flow;bool targetPresent=false;
    Gen3Curve curve=Gen3Curve::Instant;int8_t skip=-1;
    // target start,end,time,volume; stop time,pressureAbove,pressureBelow,
    // flowAbove,flowBelow,weight,waterPumpedInPhase.
    std::array<Gen3Number,4> target{};std::array<Gen3Number,7> stops{};
    Gen3Number restriction{},temperature{};uint16_t issues=0;
};
struct Gen3Preview {
    static constexpr size_t Capacity=32;
    static constexpr bool executable=false;
    Gen3Text name{};Gen3Number temperature{};std::array<Gen3Phase,Capacity> phases{};
    size_t count=0; // source identity validated but never retained
    std::array<Gen3Number,3> global{},recipe{}; // time,weight,water; dose,out,ratio
    int8_t manualPressure=-1,manualFlow=-1;uint16_t issues=0;
};
enum class Gen3Result:uint8_t {PreviewOnly,Invalid,TooLarge};
// Trusted service-supplied screening envelope, not hardware limits. All
// dimensions except time are in thousandths of the documented wire unit.
// No defaults; a zero/invalid policy cannot approve a preview.
struct Gen3ScreenPolicy {
    uint32_t minTemperatureMilli=0,maxTemperatureMilli=0,maxPressureMilli=0,maxFlowMilli=0,maxTimeMs=0,maxWaterMilli=0,maxWeightMilli=0,maxDoseMilli=0,maxRatioMilli=0;
    bool valid()const{return minTemperatureMilli&&maxTemperatureMilli>=minTemperatureMilli&&maxPressureMilli&&maxFlowMilli&&maxTimeMs&&maxWaterMilli&&maxWeightMilli&&maxDoseMilli&&maxRatioMilli;}
};
enum class Gen3ScreenResult:uint8_t {PreviewOnly,Invalid,TooLarge,InvalidPolicy,OutsidePolicy,Unsupported};
class Gen3ProfilePreview {
    using Reader=NativeProfileJson::Reader;
public:
    static constexpr size_t MaxBytes=16384, MaxNumberToken=64;
    // out is a caller-owned scratch/index; invalidated on every failed parse.
    // Retain the exact immutable input for as long as any spans are used.
    // Names remain untrusted data; never concatenate into HTML/HMI/path.
    static Gen3Result parse(const char* bytes,size_t length,Gen3Preview& out){
        out=Gen3Preview{};
        if(length>MaxBytes)return Gen3Result::TooLarge;
        if(!bytes||!length)return Gen3Result::Invalid;
        Reader r{bytes,length};Gen3Number discarded{};
        const bool ok=object(r,{"name","waterTemperature","phases","globalStopConditions","recipe","id"},7,[&](int k){
            switch(k){case 0:return text(r,out.name,true);case 1:return number(r,out.temperature)&&out.temperature.positive;
            case 2:return phases(r,out);case 3:return global(r,out);case 4:return recipe(r,out);case 5:return number(r,discarded,true);default:return false;}
        })&&r.done();
        if(!ok){out=Gen3Preview{};return Gen3Result::Invalid;}
        if(out.manualPressure==1||out.manualFlow==1)out.issues|=Gen3GlobalManual;
        if(!any(out.global))out.issues|=Gen3NoStop;
        if(out.global[1].positive)out.issues|=Gen3Weight;
        for(size_t i=0;i<out.count;++i)if(out.phases[i].issues&Gen3Weight)out.issues|=Gen3Weight;
        return Gen3Result::PreviewOnly;
    }
    // Reparse source bytes, never trust a caller-crafted index. Successful
    // screening still means PREVIEW ONLY, regardless of the policy. An
    // out-of-policy or unsupported result retains its structural preview.
    static Gen3ScreenResult screen(const char* bytes,size_t length,const Gen3ScreenPolicy& policy,Gen3Preview& out){
        if(!policy.valid()){out=Gen3Preview{};return Gen3ScreenResult::InvalidPolicy;}
        const auto parsed=parse(bytes,length,out);
        if(parsed!=Gen3Result::PreviewOnly)return parsed==Gen3Result::TooLarge?Gen3ScreenResult::TooLarge:Gen3ScreenResult::Invalid;
        auto upper=[&](const Gen3Number& n,uint32_t cap,unsigned scale=3){return !n.wire.present()||compare(bytes,n,cap,scale)<=0;};
        auto temperature=[&](const Gen3Number& n){return !n.positive||(compare(bytes,n,policy.minTemperatureMilli,3)>=0&&upper(n,policy.maxTemperatureMilli));};
        if(!temperature(out.temperature)||!upper(out.global[0],policy.maxTimeMs,0)||!upper(out.global[1],policy.maxWeightMilli)||!upper(out.global[2],policy.maxWaterMilli))return Gen3ScreenResult::OutsidePolicy;
        if(out.manualPressure==1||out.manualFlow==1)return Gen3ScreenResult::Unsupported;
        if(!upper(out.recipe[0],policy.maxDoseMilli)||!upper(out.recipe[1],policy.maxWeightMilli)||!upper(out.recipe[2],policy.maxRatioMilli))return Gen3ScreenResult::OutsidePolicy;
        for(size_t i=0;i<out.count;++i){const auto& p=out.phases[i];
            if(p.type==Gen3Type::Manual)return Gen3ScreenResult::Unsupported;
            const uint32_t cap=p.type==Gen3Type::Flow?policy.maxFlowMilli:policy.maxPressureMilli;
            const uint32_t restrictionCap=p.type==Gen3Type::Flow?policy.maxPressureMilli:policy.maxFlowMilli;
            if(p.targetPresent){if(!upper(p.target[0],cap)||!upper(p.target[1],cap)||!upper(p.target[2],policy.maxTimeMs,0))return Gen3ScreenResult::OutsidePolicy;if(p.target[3].positive)return Gen3ScreenResult::Unsupported;}
            if(!upper(p.restriction,restrictionCap)||!temperature(p.temperature)||!upper(p.stops[0],policy.maxTimeMs,0)||!upper(p.stops[1],policy.maxPressureMilli)||!upper(p.stops[2],policy.maxPressureMilli)||!upper(p.stops[3],policy.maxFlowMilli)||!upper(p.stops[4],policy.maxFlowMilli)||!upper(p.stops[5],policy.maxWeightMilli)||!upper(p.stops[6],policy.maxWaterMilli))return Gen3ScreenResult::OutsidePolicy;
        }
        return Gen3ScreenResult::PreviewOnly;
    }
private:
    template<class F> static bool object(Reader& r,std::initializer_list<const char*> keys,unsigned required,F&& parse){
        if(!r.take('{'))return false;
        unsigned seen=0;
        if(!r.take('}')){do{const int k=r.key(keys);if(k<0||(seen&(1u<<k))||!r.take(':')||!parse(k))return false;seen|=1u<<k;}while(r.take(','));if(!r.take('}'))return false;}
        return (seen&required)==required;
    }
    // Exact base-10 comparison: no binary floating point, overflow, locale,
    // or tiny nonzero rounding to a sentinel. Reader checks JSON grammar.
    struct DecimalDigits {
        char digits[64]{};size_t n=0,first=0;int point=0;bool negative=false;
        bool positive()const{return first<n;}
        bool whole()const{if(!positive())return true;if(point<=0)return false;for(size_t i=first+size_t(point);i<n;++i)if(digits[i]!='0')return false;return true;}
        bool parse(const char* token){
            const char* p=token;negative=*p=='-';if(negative)++p;
            size_t frac=0;bool dot=false;
            while(*p&&*p!='e'&&*p!='E'){if(*p=='.')dot=true;else{digits[n++]=*p;if(dot)++frac;}++p;}
            int exponent=0;if(*p){++p;const bool minus=*p=='-';if(*p=='-'||*p=='+')++p;while(*p){if(exponent>128)return false;exponent=exponent*10+(*p++-'0');}if(minus)exponent=-exponent;}
            exponent-=int(frac);if(exponent< -64||exponent>64)return false;
            while(first<n&&digits[first]=='0')++first;
            point=int(n-first)+exponent;
            return !negative||!positive();
        }
        // cap is a positive decimal coefficient, with scale digits after the
        // decimal point. Zero bounds are handled separately by the caller.
        int compare(const char* cap,int caplen,unsigned scale=0)const{
            if(!positive())return -1;
            const int capPoint=caplen-int(scale);if(point!=capPoint)return point<capPoint?-1:1;
            for(int i=0;i<caplen;++i){const char d=first+size_t(i)<n?digits[first+i]:'0';if(d!=cap[i])return d<cap[i]?-1:1;}
            for(size_t i=first+size_t(caplen);i<n;++i)if(digits[i]!='0')return 1;
            return 0;
        }
    };
    static bool number(Reader& r,Gen3Number& out,bool integer=false){
        r.ws();const size_t start=r.pos;char token[MaxNumberToken+1];if(!r.token(token,false))return false;
        DecimalDigits d;if(!d.parse(token))return false;
        if(integer&&!d.whole())return false;
        const char* cap=integer?"4294967295":"9007199254740991";
        if(d.compare(cap,int(std::strlen(cap)))>0)return false;
        out={{uint16_t(start),uint8_t(r.pos-start)},d.positive()};return true;
    }
    // Only called for a span from a successful fresh structural parse. The
    // service must keep the input immutable during this entire operation.
    static int compare(const char* bytes,const Gen3Number& n,uint32_t bound,unsigned scale){
        if(!n.positive)return bound?-1:0;
        if(!bound)return 1;
        char token[MaxNumberToken+1]{};std::memcpy(token,bytes+n.wire.offset,n.wire.length);DecimalDigits d;
        if(!d.parse(token))return 1;
        char b[10];int first=10;do{b[--first]=char('0'+bound%10);bound/=10;}while(bound);
        return d.compare(b+first,10-first,scale);
    }
    static bool text(Reader& r,Gen3Text& out,bool required){
        r.ws();const size_t start=r.pos;char b[128];size_t n=0;
        if(!r.string(b,sizeof b,n))return false;
        // Validate UTF-8 scalars, controls and common invisible/bidi formats.
        // Not a complete Unicode category database; preview only.
        bool visible=false;
        for(size_t i=0;i<n;){const auto a=uint8_t(b[i++]);uint32_t cp=a,min=0;unsigned more=0;
            if(a>=0xc2&&a<=0xdf){cp=a&31;min=0x80;more=1;}else if(a>=0xe0&&a<=0xef){cp=a&15;min=0x800;more=2;}else if(a>=0xf0&&a<=0xf4){cp=a&7;min=0x10000;more=3;}else if(a>=0x80)return false;
            if(more>n-i)return false;
            for(unsigned j=0;j<more;++j){auto v=uint8_t(b[i++]);if((v&0xc0)!=0x80)return false;cp=(cp<<6)|(v&63);}
            if(cp<min||cp>0x10ffff||(cp>=0xd800&&cp<=0xdfff)||cp<32||(cp>=127&&cp<=159)||cp==0xad||cp==0x61c||cp==0x180e||(cp>=0x200b&&cp<=0x200f)||(cp>=0x202a&&cp<=0x202e)||(cp>=0x2060&&cp<=0x206f)||cp==0xfeff||(cp>=0xe000&&cp<=0xf8ff)||(cp>=0xf0000&&cp<=0x10fffd)||(cp&0xffff)>=0xfffe)return false;
            visible|=!(cp==32||cp==0xa0||cp==0x1680||(cp>=0x2000&&cp<=0x200a)||cp==0x2028||cp==0x2029||cp==0x202f||cp==0x205f||cp==0x3000);
        }
        if(required&&!visible)return false;
        out={uint16_t(start),uint16_t(r.pos-start)};return true;
    }
    static bool boolean(Reader& r,int8_t& out){bool b=false;if(!r.boolean(b))return false;out=b?1:0;return true;}
    template<class E> static bool enumeration(Reader& r,std::initializer_list<const char*> names,E& e){const int k=r.key(names);if(k<0)return false;e=static_cast<E>(k);return true;}
    template<size_t N> static bool any(const std::array<Gen3Number,N>& a){for(auto x:a)if(x.positive)return true;return false;}
    static bool target(Reader& r,Gen3Phase& p){p.targetPresent=true;return object(r,{"start","end","time","volume","curve"},18,[&](int k){return k==4?enumeration(r,{"INSTANT","LINEAR","EASE_IN","EASE_OUT","EASE_IN_OUT"},p.curve):number(r,p.target[k],k==2);});}
    static bool phase(Reader& r,Gen3Phase& p){
        if(!object(r,{"name","type","target","restriction","stopConditions","waterTemperature","skip"},2,[&](int k){
            switch(k){case 0:return text(r,p.name,false);case 1:return enumeration(r,{"FLOW","PRESSURE","MANUAL"},p.type);case 2:return target(r,p);case 3:return number(r,p.restriction);
            case 4:return object(r,{"time","pressureAbove","pressureBelow","flowAbove","flowBelow","weight","waterPumpedInPhase"},0,[&](int j){return number(r,p.stops[j],j==0);});
            case 5:return number(r,p.temperature);case 6:return boolean(r,p.skip);default:return false;}
        })||(!p.targetPresent&&p.type!=Gen3Type::Manual))return false;
        if(p.type==Gen3Type::Manual)p.issues|=Gen3Manual;
        if(p.skip==1)p.issues|=Gen3Skip;
        if(p.temperature.positive)p.issues|=Gen3Temperature;
        if(p.targetPresent){if(p.target[3].positive)p.issues|=Gen3Volume;if(p.curve!=Gen3Curve::Instant){if(!p.target[2].positive&&!p.target[3].positive)p.issues|=Gen3RampDuration;if(!p.target[0].positive)p.issues|=Gen3RampStart;}}
        if(!any(p.stops))p.issues|=Gen3NoStop;
        if(p.stops[5].positive)p.issues|=Gen3Weight;
        return true;
    }
    static bool phases(Reader& r,Gen3Preview& out){if(!r.take('['))return false;bool active=false;do{if(out.count==out.Capacity||!phase(r,out.phases[out.count]))return false;active|=out.phases[out.count++].skip!=1;}while(r.take(','));return r.take(']')&&active;}
    static bool global(Reader& r,Gen3Preview& out){return object(r,{"time","weight","waterPumped","switchToManualPressureCtrl","switchToManuaFlowCtrl"},0,[&](int k){if(k==3)return boolean(r,out.manualPressure);if(k==4)return boolean(r,out.manualFlow);return number(r,out.global[k],k==0);});}
    static bool recipe(Reader& r,Gen3Preview& out){return object(r,{"coffeeIn","coffeeOut","ratio"},0,[&](int k){return number(r,out.recipe[k]);});}
};
}
