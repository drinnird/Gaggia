#pragma once
// Shadow controller-policy candidate; no physical or remote start authority. Time is
// monotonic, volume is estimated pumped water, never estimated beverage mass.
#include <cstdint>
#include <cmath>
namespace gaggia::target {
enum class AutoStopMode:uint8_t {None,Time,Volume,Weight};
enum class AutoStopResult:uint8_t {Continue,Reached,Unavailable,Invalid};
struct AutoStopLimits {uint32_t seconds=0,volumeMl=0;uint64_t maxEvidenceAgeUs=0;};
struct AutoStopEvidence {uint64_t shot=0,now=0,waterAt=0;float waterMl=0;bool waterValid=false;};
class AutoStopPolicy {
public:
    bool begin(uint64_t shot,uint64_t start,AutoStopMode mode,uint32_t value,AutoStopLimits l){
        if(active_||!shot||shot<=lastShot_)return false;
        if(mode==AutoStopMode::None){if(value)return false;}
        else if(mode==AutoStopMode::Time){if(!value||value>l.seconds)return false;}
        else if(mode==AutoStopMode::Volume){if(!value||value>l.volumeMl||!l.maxEvidenceAgeUs)return false;}
        else return false; // no qualified scale
        active_=true;lastShot_=shot;start_=lastNow_=start;mode_=mode;value_=value;limits_=l;reached_=invalid_=false;haveWater_=false;return true;
    }
    AutoStopResult observe(const AutoStopEvidence& e){
        if(!active_||e.shot!=lastShot_)return AutoStopResult::Invalid;
        if(invalid_)return AutoStopResult::Invalid;
        if(e.now<lastNow_){invalid_=true;return AutoStopResult::Invalid;}
        lastNow_=e.now;if(reached_)return AutoStopResult::Reached;
        if(mode_==AutoStopMode::None)return AutoStopResult::Continue;
        if(mode_==AutoStopMode::Time){reached_=e.now-start_>=uint64_t(value_)*1000000;}
        else {
            if(!e.waterValid||!std::isfinite(e.waterMl)||e.waterMl<0||e.waterAt<start_||e.waterAt>e.now||e.now-e.waterAt>limits_.maxEvidenceAgeUs)return AutoStopResult::Unavailable;
            if(haveWater_&&(e.waterAt<lastWaterAt_||e.waterMl<lastWater_||(e.waterAt==lastWaterAt_&&e.waterMl!=lastWater_))){invalid_=true;return AutoStopResult::Invalid;}
            haveWater_=true;lastWaterAt_=e.waterAt;lastWater_=e.waterMl;reached_=double(e.waterMl)>=double(value_);
        }
        return reached_?AutoStopResult::Reached:AutoStopResult::Continue;
    }
    bool end(uint64_t shot){if(!active_||shot!=lastShot_)return false;active_=false;return true;}
private:
    AutoStopLimits limits_{};AutoStopMode mode_=AutoStopMode::None;uint64_t lastShot_=0,start_=0,lastNow_=0,lastWaterAt_=0;uint32_t value_=0;float lastWater_=0;bool active_=false,reached_=false,invalid_=false,haveWater_=false;
};
}
