#pragma once
#include "../control/ControlPrimitives.h"
namespace gaggia::target {
// One owner, absolute control deadlines, no replay after a stall. Telemetry
// counters are diagnostic; the machine policy independently handles stale
// control grants. Watchdog feed must follow successful commit, not UI activity.
struct RuntimeStats {uint64_t releases=0,missed=0,maxLateness=0,commits=0,rejections=0;};
class RuntimeSchedule {
public:
    bool begin(uint64_t now,uint64_t period){if(started_)return false;started_=schedule_.start(now,period);return started_;}
    template<class Commit,class Failed,class Feed> bool poll(uint64_t now,Commit&& commit,Failed&& failed,Feed&& feed){
        const auto r=schedule_.poll(now);
        if(r.error){failed();return false;}
        if(!r.due)return true;
        ++stats_.releases;stats_.missed+=r.missed;if(r.late>stats_.maxLateness)stats_.maxLateness=r.late;
        if(!commit()){++stats_.rejections;failed();return false;}
        ++stats_.commits;feed();return true;
    }
    RuntimeStats stats()const{return stats_;}
private:
    control::Periodic schedule_;RuntimeStats stats_{};bool started_=false;
};
}
