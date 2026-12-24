#include "TelemetryJson.h"
#include <cassert>
#include <iostream>
#include <limits>
#include <string>
using namespace gaggia::target;
constexpr uint64_t start=1000000;
static const gaggia::control::Policy policy{1,170,-.2f,12,150000,30000,20000,20000,180000000};
static LiveTelemetry sample(TelemetryCapture& cap,uint64_t t,MachineMode mode=MachineMode::Brew,bool good=true,bool manual=false,bool steam=false,bool committed=true){
    MachineInput i{};i.brew=mode==MachineMode::Brew||mode==MachineMode::ShotComplete||steam;i.steam=steam;
    i.pressure={8.5f,t,good};i.temperature={93.2f,t,good};MachineView v{};v.mode=mode;
    v.grant={{45,false,true},t,t+5000,true};
    ShotEstimate e{};e.valid=good;e.flow=2.5f;e.weight=18.1f;e.water=29.2f;
    return cap.capture(t,v,i,e,policy,committed,2,manual);
}
int main(){
    unsigned rows=0;
    // 4x durations, including longer than the physical RAM retention window.
    for(uint64_t duration:{75000000ULL,180000000ULL,240000000ULL,600000000ULL}){
        TelemetryCapture cap;ShotTrace<768> trace;
        for(uint64_t t=start;t<start+duration;t+=5000){auto s=sample(cap,t);trace.consume(t,s);trace.consume(t,s);}
        auto final=sample(cap,start+duration,MachineMode::ShotComplete);trace.consume(final.captured,final);
        auto sum=trace.summary();const auto samples=duration/200000;
        assert(sum.id==1&&sum.elapsedUs==duration&&sum.end==ShotEnd::ProfileComplete&&sum.count==std::min<uint64_t>(768,samples)&&sum.discarded==samples-sum.count&&sum.missedSlots==0&&sum.finalEstimateAvailable&&sum.finalWeight==18.1f);
        for(size_t i=0;i<sum.count;++i){TracePoint p;assert(trace.point(i,p));assert(p.elapsedUs==(sum.discarded+i)*200000&&p.flags==(TracePressure|TraceTemp|TraceEstimate|TraceDemand|TraceHeatKnown)&&p.phase==2&&p.pump==45);char line[192];assert(traceCsv(p,line,sizeof line));assert(std::string(line).find(",8.500,93.200,2.500,18.100,29.200,45,2,0\n")!=std::string::npos);++rows;}
        TracePoint none;assert(!trace.point(sum.count,none));assert(trace.pointByOrdinal(sum.id,sum.discarded,none)&&none.elapsedUs==sum.discarded*200000);assert(!trace.pointByOrdinal(sum.id+1,sum.discarded,none));if(sum.discarded)assert(!trace.pointByOrdinal(sum.id,sum.discarded-1,none));
        // Exhaust every retained cursor, including pages crossing ring wrap.
        for(size_t i=0;i<=sum.count;++i){std::array<TracePoint,16> page{};const size_t n=std::min<size_t>(page.size(),sum.count-i);assert(trace.copyRange(sum.id,sum.discarded+i,page.data(),n));for(size_t j=0;j<n;++j){TracePoint expected;assert(trace.point(i+j,expected)&&page[j].elapsedUs==expected.elapsedUs&&page[j].flags==expected.flags&&page[j].pressure==expected.pressure&&page[j].temp==expected.temp&&page[j].flow==expected.flow&&page[j].weight==expected.weight&&page[j].water==expected.water&&page[j].pump==expected.pump&&page[j].phase==expected.phase);}}
        TracePoint untouched{};untouched.elapsedUs=123;assert(!trace.copyRange(sum.id,sum.discarded+sum.count,&untouched,1)&&untouched.elapsedUs==123);assert(!trace.copyRange(sum.id+1,sum.discarded,&untouched,1)&&untouched.elapsedUs==123);assert(!trace.copyRange(sum.id,sum.discarded,nullptr,1));
        // Same completed ID never extends duration on later idle ticks.
        auto idle=sample(cap,start+duration+1000000,MachineMode::Idle);trace.consume(idle.captured,idle);assert(trace.summary().elapsedUs==duration);
        auto next=sample(cap,start+duration+2000000,MachineMode::Brew,true,true);trace.consume(next.captured,next);assert(trace.summary().id==2&&trace.summary().manual&&trace.summary().count==1);assert(trace.point(0,none)&&none.phase==255&&none.elapsedUs==0);assert(!trace.pointByOrdinal(sum.id,sum.discarded,none));
    }
    // Dropouts and late first observation: mark gaps, no catch-up points.
    {TelemetryCapture cap;ShotTrace<5> trace;sample(cap,start);auto s=sample(cap,start+650000);trace.consume(s.captured,s);auto sum=trace.summary();assert(sum.lateStart&&sum.missedSlots==3&&sum.count==1);TracePoint p;assert(trace.point(0,p)&&(p.flags&TraceGap));
        auto gap=sample(cap,start+1400000,MachineMode::Brew,false);trace.consume(gap.captured,gap);assert(trace.summary().missedSlots==6&&trace.point(1,p)&&p.flags==(TraceGap|TraceDemand|TraceHeatKnown));char line[192];assert(traceCsv(p,line,sizeof line));assert(std::string(line)=="1400000,,,,,,45,2,1\n");
        // Stale/future/backwards and replayed snapshots never change history.
        auto stale=sample(cap,start+1600000);trace.consume(stale.captured+500001,stale);trace.consume(stale.captured-1,stale);trace.consume(s.captured,s);assert(trace.summary().count==2);
        trace.consume(stale.captured,stale);assert(trace.summary().count==3);
        auto fault=sample(cap,start+1800000,MachineMode::Critical,false,false,false,false);trace.consume(fault.captured,fault);assert(trace.summary().end==ShotEnd::Fault&&trace.summary().elapsedUs==1800000&&trace.summary().count==3);}
    // A completed snapshot alone provides a truthful summary, not invented points.
    {TelemetryCapture cap;ShotTrace<5> trace;sample(cap,start);auto end=sample(cap,start+1000000,MachineMode::Idle);trace.consume(end.captured,end);assert(trace.summary().lateStart&&trace.summary().count==0&&trace.summary().end==ShotEnd::SwitchReleased);}
    {TelemetryCapture cap;ShotTrace<5> trace;auto s=sample(cap,start);trace.consume(s.captured,s);auto end=sample(cap,start+10000,MachineMode::Idle,true,false,true);trace.consume(end.captured,end);assert(trace.summary().end==ShotEnd::ModeChanged);}
    // Invalid numerical fields are blank, invalid encoder requests rejected.
    {TelemetryCapture cap;ShotTrace<5> trace;auto s=sample(cap,start);s.pressure.time=start-30001;s.shot.flow=std::numeric_limits<float>::infinity();s.view.grant.expires=start;trace.consume(start,s);TracePoint p;assert(trace.point(0,p)&&p.flags==TraceTemp);char line[192];assert(traceCsv(p,line,sizeof line)&&std::string(line)=="0,,93.200,,,,,2,0\n");char small[4];assert(!traceCsv(p,small,sizeof small)&&!small[0]);assert(!traceCsv(p,nullptr,0));p.flags=TracePressure;p.pressure=std::numeric_limits<float>::quiet_NaN();assert(!traceCsv(p,line,sizeof line)&&!line[0]);}
    // JSON fixtures emitted for strict host parser, including absent/stale values.
    {TelemetryCapture cap;ShotTrace<5> trace;auto s=sample(cap,start);trace.consume(start,s);char json[512];
        assert(telemetryJson(start,&s,json,sizeof json));std::cout<<json<<"\n";
        assert(telemetryJson(start+500001,&s,json,sizeof json));std::cout<<json<<"\n";
        s.shot.flow=std::numeric_limits<float>::quiet_NaN();assert(telemetryJson(start+40000,&s,json,sizeof json));std::cout<<json<<"\n";
        assert(traceSummaryJson(start+500001,trace.summary(),json,sizeof json));std::cout<<json<<"\n";
        auto end=sample(cap,start+1000000,MachineMode::ShotComplete);trace.consume(end.captured,end);assert(traceSummaryJson(end.captured,trace.summary(),json,sizeof json));std::cout<<json<<"\n";
        char small[4];assert(!telemetryJson(start,&s,small,sizeof small)&&!small[0]);assert(!traceSummaryJson(start,trace.summary(),small,sizeof small)&&!small[0]);}
    // Heater flags preserve request provenance without growing the ring record.
    {TelemetryCapture cap;ShotTrace<8> trace;for(unsigned i=0;i<5;++i){auto s=sample(cap,start+i*200000);if(i==0)s.view.grant.demand.heat=true;if(i==1)s.view.grant.allowed=false;if(i==2)s.view.grant.expires=s.captured;if(i==3)s.view.grant.issued=s.captured+1;trace.consume(s.captured,s);TracePoint p;assert(trace.point(i,p));const bool known=i!=2&&i!=3;assert(bool(p.flags&TraceHeatKnown)==known&&bool(p.flags&TraceHeatOn)==(i==0));char json[512];assert(telemetryJson(s.captured,&s,json,sizeof json));assert(std::string(json).find(std::string("\"logical_heater_request\":")+(known?(i==0?"1":"0"):"null"))!=std::string::npos);}}
    static_assert(sizeof(TracePoint)<=40,"unexpected trace memory growth");
    std::cout<<"Shot trace: four long extractions (75/180/240/600 s), "<<rows<<" ordered CSV rows; bounded retention, gaps, consecutive shots, manual, terminal-only, stale and fault cases passed; trace bytes="<<sizeof(ShotTrace<768>)<<"\n";
}
