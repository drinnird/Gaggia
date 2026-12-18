#pragma once
#include "LocalInputs.h"
namespace gaggia::target {
// Each instance belongs to one worker. No catch-up burst; publish a fresh
// publication after one fresh read, even on a missed slot. Timestamp comes from
// transport, not scheduler. No allocation and no retry loops.
class SensorSchedule {
public:
    bool start(uint64_t now,uint64_t period){if(started_)return false;started_=true;return schedule_.start(now,period);}
    template<class Read,class Publish> bool poll(uint64_t now,Read&& read,Publish&& publish){
        if(fault_)return false;
        const auto r=schedule_.poll(now);
        if(r.error||sequence_==UINT64_MAX){fault_=true;return false;}
        if(!r.due)return true;
        // Skip obsolete deadlines, not the current acquisition.
        control::Sample value=read();
        if(!publish(SamplePublication{++sequence_,value})){fault_=true;return false;}
        return true;
    }
    bool fault()const{return fault_;}
private: control::Periodic schedule_;uint64_t sequence_=0;bool started_=false,fault_=false;
};
}
