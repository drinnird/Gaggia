#pragma once
#include "HmiLocalCatalog.h"
#include "StopPreferenceService.h"
namespace gaggia::target {
struct LocalCatalogCommand {enum Kind:uint8_t{List,Select,Receipt} kind=List;uint32_t token=0,index=0;};
inline bool parseLocalCatalogCommand(std::string_view s,LocalCatalogCommand& out){
    out={};LocalCatalogCommand c{};
    if(s=="receipt")c.kind=LocalCatalogCommand::Receipt;
    else if(s.substr(0,5)=="list "){if(!decimalPreference(s.substr(5),c.index)||c.index%3)return false;}
    else if(s.substr(0,7)=="select "){c.kind=LocalCatalogCommand::Select;auto x=s.find(' ',7);if(x==s.npos||!decimalPreference(s.substr(7,x-7),c.token)||!c.token||!decimalPreference(s.substr(x+1),c.index)||c.index>=3)return false;}
    else return false;
    out=c;return true;
}
}
