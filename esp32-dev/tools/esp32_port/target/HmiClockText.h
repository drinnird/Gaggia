#pragma once
// Display projection only. Offset must be resolved for this instant by the
// timezone owner (including DST). Never use for controller deadlines.
#include "../isolated_web/src/NetworkClock.h"
#include <array>
#include <cstdio>
namespace gaggia::target {
inline std::array<char,10> hmiClockText(webbench::ClockReading c,int offsetMinutes,bool hour12){
    std::array<char,10> out{};using R=webbench::ClockReading;
    if(c.state!=R::Synced||c.ageSeconds>=webbench::NetworkClock::StaleAfterUs/1000000||!webbench::NetworkClock::plausible(c.utc)||offsetMinutes< -720||offsetMinutes>840)return out;
    const int64_t local=c.utc+int64_t(offsetMinutes)*60;const unsigned hour=unsigned((local%86400)/3600),minute=unsigned((local%3600)/60);
    if(hour12)std::snprintf(out.data(),out.size(),"%u:%02u %s",hour%12?hour%12:12,minute,hour<12?"AM":"PM");else std::snprintf(out.data(),out.size(),"%02u:%02u",hour,minute);
    return out;
}
}
