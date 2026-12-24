#pragma once
// Compatibility analysis and explicit native conversion for user review.
// No library mutation, GPIO, storage or execution authorization.
#include "Gen3ProfilePreview.h"
namespace gaggia::target {
enum class Gen3Gap:uint32_t {
    GlobalTemperature=1u<<0, RecipeMetadata=1u<<1, NativePhaseCapacity=1u<<2,
    NativeNameCapacity=1u<<3, GlobalManual=1u<<4, ManualPhase=1u<<5,
    SkippedPhase=1u<<6, PhaseTemperature=1u<<7, VolumeRamp=1u<<8,
    DynamicRampStart=1u<<9, MissingRampDuration=1u<<10, NoPhaseStop=1u<<11,
    WeightSemantics=1u<<12, VolumeSemantics=1u<<13, ZeroOrMissingStop=1u<<14,
    TimeRepresentation=1u<<15, FloatRepresentation=1u<<16,
    PhaseName=1u<<17, PredictiveMetadata=1u<<18, GlobalStopSemantics=1u<<19,
    RampCurveSemantics=1u<<20, RestrictionSemantics=1u<<21, StopComparisonSemantics=1u<<22
};
constexpr uint32_t gap(Gen3Gap g){return static_cast<uint32_t>(g);}
struct Gen3CompatibilityReport {
    static constexpr bool executable=false;
    Gen3ScreenResult screening=Gen3ScreenResult::Invalid;
    uint32_t profile=0;size_t phases=0,activePhases=0;
    std::array<uint32_t,Gen3Preview::Capacity> phase{};
};
class Gen3Compatibility {
public:
    // An explicit gap inventory, not a converter. Flags indicate missing
    // native fields or unresolved behavior; absence of a flag never approves
    // execution. The same source bytes must remain immutable during analysis.
    static Gen3CompatibilityReport analyze(const char* bytes,size_t n,const Gen3ScreenPolicy& policy,Gen3Preview& preview){
        Gen3CompatibilityReport out{};
        out.screening=Gen3ProfilePreview::screen(bytes,n,policy,preview);
        if(out.screening==Gen3ScreenResult::Invalid||out.screening==Gen3ScreenResult::TooLarge||out.screening==Gen3ScreenResult::InvalidPolicy)return out;
        out.phases=preview.count;
        out.profile=gap(Gen3Gap::GlobalTemperature)|gap(Gen3Gap::PredictiveMetadata);
        // Native v2 has temperature fields, but Gen3 temperature units, inheritance,
        // phase timing and control equivalence remain unqualified. Dose/yield metadata is absent.
        if(!fitsName(bytes,preview.name))out.profile|=gap(Gen3Gap::NativeNameCapacity);
        for(const auto& v:preview.recipe)if(v.wire.present())out.profile|=gap(Gen3Gap::RecipeMetadata);
        if(preview.manualPressure==1||preview.manualFlow==1)out.profile|=gap(Gen3Gap::GlobalManual);
        if(preview.count>Program::Capacity)out.profile|=gap(Gen3Gap::NativePhaseCapacity);
        // Even a missing global stop has behavior that must be compared.
        out.profile|=gap(Gen3Gap::GlobalStopSemantics);
        if(preview.global[1].positive)out.profile|=gap(Gen3Gap::WeightSemantics);
        if(preview.global[2].positive)out.profile|=gap(Gen3Gap::VolumeSemantics);
        for(const auto& v:preview.global)if(!v.positive)out.profile|=gap(Gen3Gap::ZeroOrMissingStop);
        if(!fitsTime(bytes,preview.global[0]))out.profile|=gap(Gen3Gap::TimeRepresentation);
        for(size_t j=1;j<preview.global.size();++j)if(!fitsFloat(bytes,preview.global[j]))out.profile|=gap(Gen3Gap::FloatRepresentation);
        for(size_t i=0;i<preview.count;++i){
            const auto& p=preview.phases[i];uint32_t& f=out.phase[i];
            if(p.skip==1)f|=gap(Gen3Gap::SkippedPhase);else ++out.activePhases;
            if(p.name.present())f|=gap(Gen3Gap::PhaseName);
            if(p.type==Gen3Type::Manual)f|=gap(Gen3Gap::ManualPhase);
            if(p.temperature.positive)f|=gap(Gen3Gap::PhaseTemperature);
            if(p.target[3].positive)f|=gap(Gen3Gap::VolumeRamp);
            if(p.targetPresent&&p.curve!=Gen3Curve::Instant){
                f|=gap(Gen3Gap::RampCurveSemantics);
                if(!p.target[0].positive)f|=gap(Gen3Gap::DynamicRampStart);
                if(!p.target[2].positive&&!p.target[3].positive)f|=gap(Gen3Gap::MissingRampDuration);
            }
            if(p.restriction.wire.present())f|=gap(Gen3Gap::RestrictionSemantics);
            if(p.issues&Gen3NoStop)f|=gap(Gen3Gap::NoPhaseStop);
            if(p.stops[5].positive)f|=gap(Gen3Gap::WeightSemantics);
            if(p.stops[6].positive)f|=gap(Gen3Gap::VolumeSemantics);
            for(const auto& v:p.stops)if(!v.positive)f|=gap(Gen3Gap::ZeroOrMissingStop);else f|=gap(Gen3Gap::StopComparisonSemantics);
            if(!fitsTime(bytes,p.stops[0]))f|=gap(Gen3Gap::TimeRepresentation);
            for(size_t j=0;j<2;++j)if(!fitsFloat(bytes,p.target[j]))f|=gap(Gen3Gap::FloatRepresentation);
            if(!fitsFloat(bytes,p.restriction))f|=gap(Gen3Gap::FloatRepresentation);
            for(size_t j=1;j<p.stops.size();++j)if(!fitsFloat(bytes,p.stops[j]))f|=gap(Gen3Gap::FloatRepresentation);
        }
        return out;
    }
    // Explicit native translation for review/editing. Global stop suggestions
    // remain in the original source; none are armed by importing. Phase weight
    // exits cannot be represented without a qualified scale and are rejected.
    // No equivalence claim: the result uses the native engine's curve and
    // restriction definitions, with predictive metadata deliberately unset.
    static bool convert(const char* bytes,size_t n,const Gen3ScreenPolicy& policy,
                        const PhaseLimits& limits,Gen3Preview& preview,NativeRecipe& out){
        if(Gen3ProfilePreview::screen(bytes,n,policy,preview)!=Gen3ScreenResult::PreviewOnly)return false;
        NativeRecipe v{};NativeProfileJson::Reader r{bytes+preview.name.offset,preview.name.length};
        char name[ProfileName::Capacity];size_t length=0;
        if(!r.string(name,sizeof name,length)||!r.done()||!v.name.assign(name,length))return false;
        auto scalar=[&](const Gen3Number& field,float& dest,float absent){
            if(!field.positive){dest=absent;return true;}
            double d=0;if(!numeric(bytes,field,d)||!fitsFloat(bytes,field))return false;
            dest=static_cast<float>(d);return std::isfinite(dest)&&dest>0;
        };
        auto time=[&](const Gen3Number& field,uint32_t& dest){
            double d=0;if(!numeric(bytes,field,d)||d>INT32_MAX||std::floor(d)!=d)return false;
            dest=static_cast<uint32_t>(d);return true;
        };
        if(!scalar(preview.temperature,v.program.temperatureC,-1))return false;
        for(size_t i=0;i<preview.count;++i){
            const auto& src=preview.phases[i];if(src.skip==1)continue;
            if(v.program.count>=Program::Capacity||!src.targetPresent||!src.target[1].wire.present()||src.type==Gen3Type::Manual||src.target[3].positive||src.stops[5].positive)return false;
            auto& p=v.program.phases[v.program.count++];p.meta.pressureMode=src.type==Gen3Type::Pressure;
            if(!scalar(src.target[0],p.start,-1)||!scalar(src.target[1],p.end,0)||
               !scalar(src.restriction,p.restriction,-1)||!scalar(src.temperature,p.temperatureC,-1))return false;
            switch(src.curve){case Gen3Curve::Instant:p.curve=Curve::Instant;break;case Gen3Curve::Linear:p.curve=Curve::Linear;break;case Gen3Curve::EaseIn:p.curve=Curve::EaseIn;break;case Gen3Curve::EaseOut:p.curve=Curve::EaseOut;break;case Gen3Curve::EaseInOut:p.curve=Curve::EaseInOut;break;}
            if(!time(src.target[2],p.transitionMs)||(p.curve!=Curve::Instant&&!p.transitionMs))return false;
            if(p.curve==Curve::Instant)p.transitionMs=0;
            uint32_t ms=0;if(!time(src.stops[0],ms))return false;
            p.stop.timeMs=ms?static_cast<int32_t>(ms):-1;
            if(!scalar(src.stops[1],p.stop.pressureAbove,-1)||!scalar(src.stops[2],p.stop.pressureBelow,-1)||
               !scalar(src.stops[3],p.stop.flowAbove,-1)||!scalar(src.stops[4],p.stop.flowBelow,-1)||
               !scalar(src.stops[6],p.stop.water,-1))return false;
        }
        if(!LegacyProgram::validate(v.program,limits))return false;
        out=v;return true;
    }
private:
    static bool fitsName(const char* bytes,Gen3Text t){
        // Decode escaped UTF-8 with the existing bounded reader, then apply
        // the native name validator; do not truncate or sanitize silently.
        NativeProfileJson::Reader r{bytes+t.offset,t.length};char text[ProfileName::Capacity];size_t n=0;ProfileName name;
        return r.string(text,sizeof text,n)&&r.done()&&name.assign(text,n);
    }
    static bool numeric(const char* bytes,const Gen3Number& v,double& d){
        d=0;if(!v.positive)return true;
        char b[65]{};std::memcpy(b,bytes+v.wire.offset,v.wire.length);
        char* end=nullptr;errno=0;d=std::strtod(b,&end);
        return !errno&&end==b+v.wire.length&&std::isfinite(d)&&d>0;
    }
    static bool fitsTime(const char* bytes,const Gen3Number& v){double d;return numeric(bytes,v,d)&&d<=INT32_MAX;}
    // Flag only a collapsed positive value or out-of-range representation,
    // not ordinary float rounding (e.g. 0.1). Control-resolution equivalence
    // still requires trace testing and is not established by this check.
    static bool fitsFloat(const char* bytes,const Gen3Number& v){double d;if(!numeric(bytes,v,d))return false;
        if(d>std::numeric_limits<float>::max())return false;
        return !v.positive||d>=std::numeric_limits<float>::min();}
};
}
