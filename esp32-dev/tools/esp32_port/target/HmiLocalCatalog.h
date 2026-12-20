#pragma once
// Service owner only. Fixed-size local profile selector, no UART pin or
// actuator authority. A future display must echo the published page token.
#include "ProfileApi.h"
#include "../control/NextionIntake.h"
namespace gaggia::target {
struct LocalProfileRow {uint32_t id=0,revision=0;std::array<char,33> label{};};
struct LocalProfilePage {uint32_t token=0,generation=0;size_t offset=0,count=0,total=0;std::array<LocalProfileRow,3> rows{};};
class HmiLocalCatalog {
public:
    ProfileResult open(ProfileApi& api,size_t offset,LocalProfilePage& out){
        out={};page_={};
        if(serial_==UINT32_MAX)return ProfileResult::Exhausted;
        if(offset%3)return ProfileResult::Invalid;
        CatalogPage p{};auto r=api.localCatalog(api.localGeneration(),offset,p);
        if(r!=ProfileResult::Ok)return r;
        LocalProfilePage v{};v.token=++serial_;v.generation=p.generation;v.offset=p.offset;v.total=p.total;v.count=std::min(p.count,v.rows.size());
        for(size_t i=0;i<v.count;++i){const auto& e=p.entries[i];auto& dest=v.rows[i];dest.id=e.id;dest.revision=e.revision;
            // Always include numeric ID to disambiguate truncation and aliases.
            auto alias=control::displayAlias(std::string_view(e.name.bytes.data(),e.name.size));
            const int n=p.factoryCount&&ProfileLibrary::isFactoryId(e.id)?std::snprintf(dest.label.data(),dest.label.size(),"%.17s",alias.data()):std::snprintf(dest.label.data(),dest.label.size(),"%.17s #%u",alias.data(),unsigned(e.id));
            if(n<=0||size_t(n)>=dest.label.size())return ProfileResult::Invalid;
        }
        page_=out=v;return ProfileResult::Ok;
    }
    void invalidate(){page_={};}
    ProfileResult select(ProfileApi& api,uint32_t token,size_t row,uint32_t& ticket){
        ticket=0;if(!token||token!=page_.token)return ProfileResult::Conflict;
        if(row>=page_.count)return ProfileResult::Invalid;
        const auto e=page_.rows[row];const auto generation=page_.generation;
        invalidate(); // one use, even on rejected admission; refresh before retry
        return api.submitLocalProfile(generation,e.id,e.revision,ticket);
    }
private: uint32_t serial_=0;LocalProfilePage page_{};
};
}
