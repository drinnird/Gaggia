#pragma once
// Historical regression adapter only; never include in the native web candidate.
#include "../../target/ProfileApi.h"
#include "HmiMainProfile.h"
namespace gaggia::target {
class LegacyHmiProfileAccess {
public:
    static ProfileResult editLocalFavoriteTemperature(ProfileApi& api,uint32_t generation,size_t slot,uint16_t deciC){
        api.pollSelection();if(api.pending_||api.localPending_||api.localReceipt_.ticket)return ProfileResult::Busy;
        if(generation!=api.bank_.generation())return ProfileResult::Conflict;
        if(slot>=ProfileLibrary::FavoriteCount||deciC<850||deciC>980)return ProfileResult::Invalid;
        const auto* r=api.bank_.find(api.bank_.favorite(slot));if(!r)return ProfileResult::Missing;
        Program proposed=r->program;proposed.temperatureC=float(deciC)/10;
        return api.bank_.replace(generation,r->id,r->revision,r->name,proposed);
    }
    static ProfileResult readLocalFavoriteTemperature(ProfileApi& api,uint32_t generation,size_t slot,uint16_t& deciC){
        if(generation!=api.bank_.generation())return ProfileResult::Conflict;
        if(slot>=ProfileLibrary::FavoriteCount)return ProfileResult::Invalid;
        const auto* r=api.bank_.find(api.bank_.favorite(slot));if(!r)return ProfileResult::Missing;
        const float t=r->program.temperatureC;if(t<85||t>98||!std::isfinite(t)||std::floor(t)!=t)return ProfileResult::Invalid;
        deciC=uint16_t(t*10);return ProfileResult::Ok;
    }
    static ProfileResult readLocalMain(ProfileApi& api,uint32_t generation,size_t slot,HmiMainFields& out){
        if(generation!=api.bank_.generation())return ProfileResult::Conflict;
        if(slot>=ProfileLibrary::FavoriteCount)return ProfileResult::Invalid;
        const auto* r=api.bank_.find(api.bank_.favorite(slot));if(!r)return ProfileResult::Missing;
        return projectHmiMain(r->program,out)?ProfileResult::Ok:ProfileResult::Invalid;
    }
    static ProfileResult editLocalMain(ProfileApi& api,uint32_t generation,size_t slot,const HmiMainFields& values){
        api.pollSelection();if(api.pending_||api.localPending_||api.localReceipt_.ticket)return ProfileResult::Busy;
        if(generation!=api.bank_.generation())return ProfileResult::Conflict;
        if(slot>=ProfileLibrary::FavoriteCount)return ProfileResult::Invalid;
        const auto* r=api.bank_.find(api.bank_.favorite(slot));if(!r)return ProfileResult::Missing;
        Program proposed=r->program;if(!editHmiMain(proposed,values))return ProfileResult::Invalid;
        return api.bank_.replace(generation,r->id,r->revision,r->name,proposed);
    }
    static ProfileResult readLocalPhase(ProfileApi& api,uint32_t generation,size_t slot,int page,HmiPhaseFields& out){
        if(generation!=api.bank_.generation())return ProfileResult::Conflict;
        if(slot>=ProfileLibrary::FavoriteCount)return ProfileResult::Invalid;
        const auto* r=api.bank_.find(api.bank_.favorite(slot));if(!r)return ProfileResult::Missing;
        return projectHmiPhase(r->program,page,out)?ProfileResult::Ok:ProfileResult::Invalid;
    }
    static ProfileResult editLocalPhase(ProfileApi& api,uint32_t generation,size_t slot,int page,const HmiPhaseFields& values){
        api.pollSelection();if(api.pending_||api.localPending_||api.localReceipt_.ticket)return ProfileResult::Busy;
        if(generation!=api.bank_.generation())return ProfileResult::Conflict;
        if(slot>=ProfileLibrary::FavoriteCount)return ProfileResult::Invalid;
        const auto* r=api.bank_.find(api.bank_.favorite(slot));if(!r)return ProfileResult::Missing;
        Program proposed=r->program;if(!editHmiPhase(proposed,page,values))return ProfileResult::Invalid;
        return api.bank_.replace(generation,r->id,r->revision,r->name,proposed);
    }
};
}
