#pragma once
// Shared native recipe editor, single trusted service owner. No transport,
// authentication, storage I/O or actuator APIs. External callers must be
// authenticated and input bytes immutable for the duration of each call.
#include "NativeProfileJson.h"
#include "ProfileCatalog.h"
namespace gaggia::target {
enum class EditStatus:uint8_t {Ok,Conflict,Missing,Invalid,TooLarge,NoSpace,Full,Exhausted,Busy};
struct EditReceipt {EditStatus status=EditStatus::Invalid;uint32_t generation=0,id=0,revision=0;};
class ProfileEditor {
public:
    ProfileEditor(ProfileLibrary& bank,PhaseLimits limits):bank_(bank),limits_(limits){}
    void configureLimits(PhaseLimits limits){limits_=limits;} // prelaunch owner only
    EditReceipt create(uint32_t expected,const char* bytes,size_t n){
        if(expected!=bank_.generation())return receipt(EditStatus::Conflict);
        NativeRecipe recipe{};auto decoded=NativeProfileJson::decode(bytes,n,limits_,recipe);
        if(decoded!=NativeJsonResult::Ok)return receipt(map(decoded));
        uint32_t id=0;auto result=bank_.create(expected,recipe.name,recipe.program,id);
        return receipt(map(result),id,result==ProfileResult::Ok?1:0);
    }
    EditReceipt replace(uint32_t expected,uint32_t id,uint32_t revision,const char* bytes,size_t n){
        if(expected!=bank_.generation())return receipt(EditStatus::Conflict);
        const auto* r=bank_.find(id);if(!r)return receipt(EditStatus::Missing);
        if(r->revision!=revision)return receipt(EditStatus::Conflict);
        NativeRecipe recipe{};auto decoded=NativeProfileJson::decode(bytes,n,limits_,recipe);
        if(decoded!=NativeJsonResult::Ok)return receipt(map(decoded));
        auto result=bank_.replace(expected,id,revision,recipe.name,recipe.program);
        return receipt(map(result),result==ProfileResult::Ok?id:0,result==ProfileResult::Ok?revision+1:0);
    }
    EditReceipt erase(uint32_t expected,uint32_t id,uint32_t revision){return receipt(map(bank_.erase(expected,id,revision)));}
    EditReceipt favorite(uint32_t expected,size_t slot,uint32_t id){return receipt(map(bank_.setFavorite(expected,slot,id)));}
    EditReceipt exportRecipe(uint32_t expected,uint32_t id,uint32_t revision,char* output,size_t cap,size_t& n)const{
        n=0;if(expected!=bank_.generation())return receipt(EditStatus::Conflict);
        const auto* r=bank_.find(id);if(!r)return receipt(EditStatus::Missing);
        if(r->revision!=revision)return receipt(EditStatus::Conflict);
        auto result=NativeProfileJson::encode(r->name,r->program,limits_,output,cap,n);
        return receipt(map(result),result==NativeJsonResult::Ok?id:0,result==NativeJsonResult::Ok?revision:0);
    }
    // Service uses this to request a deferred save, not to authorize flash.
    bool dirty(uint32_t durableGeneration)const{return bank_.generation()!=durableGeneration;}
private:
    EditReceipt receipt(EditStatus status,uint32_t id=0,uint32_t rev=0)const{return {status,bank_.generation(),id,rev};}
    static EditStatus map(NativeJsonResult s){switch(s){case NativeJsonResult::Ok:return EditStatus::Ok;case NativeJsonResult::Invalid:return EditStatus::Invalid;case NativeJsonResult::TooLarge:return EditStatus::TooLarge;case NativeJsonResult::NoSpace:return EditStatus::NoSpace;}return EditStatus::Invalid;}
    static EditStatus map(ProfileResult s){switch(s){case ProfileResult::Ok:return EditStatus::Ok;case ProfileResult::Conflict:return EditStatus::Conflict;case ProfileResult::Missing:return EditStatus::Missing;case ProfileResult::Invalid:return EditStatus::Invalid;case ProfileResult::Full:return EditStatus::Full;case ProfileResult::Exhausted:return EditStatus::Exhausted;case ProfileResult::Busy:return EditStatus::Busy;}return EditStatus::Invalid;}
    ProfileLibrary& bank_;PhaseLimits limits_;
};
}
