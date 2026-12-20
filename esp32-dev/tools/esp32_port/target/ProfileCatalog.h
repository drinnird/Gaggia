#pragma once
#include "ProfileLibrary.h"
namespace gaggia::target {
// Service-owner read-only projection. Pagination is generation checked so an
// edit between page requests cannot silently reorder or omit a recipe.
struct CatalogEntry {uint32_t id=0,revision=0;ProfileName name{};uint8_t phases=0;};
struct CatalogPage {
    static constexpr size_t Capacity=4;
    uint32_t generation=0;size_t offset=0,count=0,total=0,factoryCount=0;
    std::array<uint32_t,ProfileLibrary::FavoriteCount> favorites{};
    std::array<CatalogEntry,Capacity> entries{};
};
inline ProfileResult catalogPage(const ProfileLibrary& bank,uint32_t expected,size_t offset,CatalogPage& out){
    out={};if(expected!=bank.generation())return ProfileResult::Conflict;
    if(offset>bank.catalogCount())return ProfileResult::Invalid;
    out.generation=expected;out.offset=offset;out.total=bank.catalogCount();out.factoryCount=bank.factoryCount();
    for(size_t i=0;i<out.favorites.size();++i)out.favorites[i]=bank.favorite(i);
    for(size_t i=offset;i<bank.catalogCount()&&out.count<out.entries.size();++i){
        const auto* r=bank.catalogAt(i);out.entries[out.count++]={r->id,r->revision,r->name,static_cast<uint8_t>(r->program.count)};
    }
    return ProfileResult::Ok;
}
inline ProfileResult profileDetail(const ProfileLibrary& bank,uint32_t generation,uint32_t id,uint32_t revision,ProfileRecord& out){
    out={};if(generation!=bank.generation())return ProfileResult::Conflict;
    const auto* r=bank.find(id);if(!r)return ProfileResult::Missing;
    if(r->revision!=revision)return ProfileResult::Conflict;
    out=*r;return ProfileResult::Ok;
}
}
