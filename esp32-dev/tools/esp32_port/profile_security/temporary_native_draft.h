#pragma once
// Bounded service-owner draft; exposed only by the optional isolated web API.
// No selection, actuator, journal, flash or automatic-save interface.
#include "../target/NativeProfileJson.h"
namespace gaggia::profile_research {
using namespace gaggia::target;
// A single volatile, revisioned native draft. The future transport must enforce
// authentication, ownership, admission, idle-state policy and durable receipts.
class TemporaryNativeDraft {
public:
    explicit TemporaryNativeDraft(PhaseLimits limits):limits_(limits){}
    TemporaryNativeDraft(const TemporaryNativeDraft&)=delete;
    TemporaryNativeDraft& operator=(const TemporaryNativeDraft&)=delete;
    bool configureLimits(PhaseLimits limits){if(revision_||present_)return false;limits_=limits;return true;}
    uint32_t revision()const{return revision_;}
    bool present()const{return present_;}
    ProfileResult replace(uint32_t expected,const char* bytes,size_t length){
        if(expected!=revision_)return ProfileResult::Conflict;
        if(revision_==UINT32_MAX)return ProfileResult::Exhausted;
        NativeRecipe candidate{};
        if(NativeProfileJson::decode(bytes,length,limits_,candidate)!=NativeJsonResult::Ok)return ProfileResult::Invalid;
        draft_=candidate;present_=true;++revision_;return ProfileResult::Ok;
    }
    ProfileResult snapshot(uint32_t expected,NativeRecipe& out)const{
        if(expected!=revision_)return ProfileResult::Conflict;
        if(!present_)return ProfileResult::Missing;
        out=draft_;return ProfileResult::Ok;
    }
    ProfileResult discard(uint32_t expected){
        if(expected!=revision_)return ProfileResult::Conflict;
        if(!present_)return ProfileResult::Missing;
        if(revision_==UINT32_MAX)return ProfileResult::Exhausted;
        draft_={};present_=false;++revision_;return ProfileResult::Ok;
    }
    // Explicit copy into the existing *in-memory* native library. This does
    // not assert durability; journal owner must separately commit and verify.
    ProfileResult copyToLibrary(uint32_t expected,ProfileLibrary& library,uint32_t generation,uint32_t& id)const{
        id=0;
        if(expected!=revision_)return ProfileResult::Conflict;
        if(!present_)return ProfileResult::Missing;
        return library.create(generation,draft_.name,draft_.program,id);
    }
private:
    PhaseLimits limits_;
    NativeRecipe draft_{};uint32_t revision_=0;bool present_=false;
};
}
