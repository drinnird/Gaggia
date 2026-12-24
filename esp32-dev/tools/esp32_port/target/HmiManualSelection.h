#pragma once
// Local bench adapter only. Explicit target AND restriction; no automatic
// start, pressure/flow mode change during a shot, or production defaults.
#include "StopPreferenceService.h"
namespace gaggia::target {
struct HmiManualSelection {bool pressure=false;uint32_t targetTenths=0,restrictionTenths=0;};
inline bool parseManualSelection(std::string_view s,HmiManualSelection& out){
    out={};uint32_t v[3]{};for(unsigned i=0;i<3;++i){auto p=s.find(' ');if((i==2)!=(p==s.npos)||!decimalPreference(s.substr(0,p),v[i]))return false;if(i<2)s.remove_prefix(p+1);}
    if(v[0]>1||!v[1]||!v[2])return false;
    out={v[0]==1,v[1],v[2]};return true;
}
inline ProfileResult submitHmiManual(ProfileApi& api,const HmiManualSelection& m,PhaseLimits l,uint32_t& ticket){
    ticket=0;const float target=float(m.targetTenths)/10.f,restriction=float(m.restrictionTenths)/10.f;
    const float maxTarget=m.pressure?l.pressure:l.flow,maxRestriction=m.pressure?l.flow:l.pressure;
    if(!m.targetTenths||!m.restrictionTenths||!std::isfinite(maxTarget)||!std::isfinite(maxRestriction)||target>maxTarget||restriction>maxRestriction)return ProfileResult::Invalid;
    return api.submitLocalManual(m.pressure,target,restriction,ticket);
}
}
