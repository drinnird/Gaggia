#pragma once
// Read-only monitoring. Neither source has a machine-command or storage path.
// The trace is written by the display/recording service, not the controller.
// A separate web service may take a bounded copy. No waiting or formatting
// under the lock; on contention the recorder skips, and the reader may retry.
#include "ProfileApi.h"
#include "TelemetryJson.h"
#include <atomic>
#include "BoundedTextWriter.h"
#include "OperationalStatus.h"
#include <cstdio>
#include <cstring>
namespace gaggia::target {
constexpr size_t TracePageCapacity=16;
struct TracePage {TraceSummary summary{};uint64_t first=0;size_t count=0;std::array<TracePoint,TracePageCapacity> points{};};
enum class TraceRead:uint8_t {Ok,Busy,Missing,Conflict};
template<size_t Capacity> class SharedTrace {
    static_assert(std::atomic<uint32_t>::is_always_lock_free,"Require lock-free service try-lock");
    struct Guard {
        std::atomic<uint32_t>& flag;bool acquired;
        explicit Guard(std::atomic<uint32_t>& f):flag(f),acquired(f.exchange(1,std::memory_order_acquire)==0){}
        ~Guard(){if(acquired)flag.store(0,std::memory_order_release);}
        Guard(const Guard&)=delete;Guard& operator=(const Guard&)=delete;
    };
public:
    bool consume(uint64_t now,const LiveTelemetry& value,const AdaptiveRuntimeReport* report=nullptr){Guard g(flag_);if(!g.acquired)return false;trace_.consume(now,value);adaptive_=report?*report:AdaptiveRuntimeReport{};return true;}
    bool adaptiveReport(AdaptiveRuntimeReport& out){Guard g(flag_);if(!g.acquired)return false;out=adaptive_;return true;}
    bool summary(TraceSummary& out){Guard g(flag_);if(!g.acquired)return false;out=trace_.summary();return true;}
    TraceRead page(uint64_t id,uint64_t ordinal,TracePage& out){
        {
            Guard g(flag_);if(!g.acquired)return TraceRead::Busy;
            const auto s=trace_.summary();if(!id||!s.id)return TraceRead::Missing;
            if(id!=s.id||ordinal<s.discarded||ordinal-s.discarded>s.count||s.discarded>UINT64_MAX-s.count)return TraceRead::Conflict;
            const size_t count=std::min<size_t>(TracePageCapacity,s.count-size_t(ordinal-s.discarded));
            if(!trace_.copyRange(id,ordinal,out.points.data(),count))return TraceRead::Conflict;
            out.summary=s;out.first=ordinal;out.count=count;
        }
        // The caller owns the output; clear unused entries after unlocking.
        std::fill(out.points.begin()+out.count,out.points.end(),TracePoint{});
        return TraceRead::Ok;
    }
private:
    std::atomic<uint32_t> flag_{0};ShotTrace<Capacity> trace_;AdaptiveRuntimeReport adaptive_{};
};
struct MonitorSources {
    bool (*live)(LiveTelemetry&)=nullptr;
    bool (*summary)(TraceSummary&)=nullptr;
    TraceRead (*page)(uint64_t,uint64_t,TracePage&)=nullptr;
    bool (*adaptive)(AdaptiveRuntimeReport&)=nullptr;
    bool (*runtime)(OperationalStatus&)=nullptr;
};
class MonitorApi {
public:
    // Four uint64 cursors; per point uint64 time, six bounded numeric strings,
    // phase, flag and keys. Includes terminator and spare margin.
    static constexpr size_t MaxReplyBytes=512+TracePageCapacity*(224+6*24);
    explicit MonitorApi(MonitorSources sources,const ProfileLibrary* bank=nullptr):sources_(sources),bank_(bank){}
    static bool handles(std::string_view path){return path=="/api/v1/runtime"||path=="/api/v1/telemetry"||path=="/api/v1/shot"||path.substr(0,13)=="/api/v1/shot/";}
    ProfileApiReply handle(const ProfileApiRequest& req,const VerifiedAccess& access,uint64_t now,char* out,size_t cap)const{
        if(!access.authenticated)return {401,0};
        if(!access.read)return {403,0};
        if(req.path.size()>ProfileApi::MaxPath)return {414,0};
        if(!handles(req.path))return {404,0};
        if(req.method!=ApiMethod::Get)return {405,0};
        if(!req.body.empty())return {400,0};
        if(!out||!cap)return {507,0};
        out[0]=0;
        if(req.path=="/api/v1/runtime"){
            OperationalStatus s{};if(!sources_.runtime||!sources_.runtime(s))return {503,0};
            BoundedTextWriter w{out,cap};w.format("{\"schema\":1,\"launch\":%u,\"initialized\":%u,\"failed\":%u,\"exited\":%u,\"enrollment\":%u,\"enrollment_failure\":%u,\"network_allowed\":%s,\"listener_active\":%s,\"physical_authority\":false,\"profile_storage\":%u,\"settings_storage\":%u}",unsigned(s.launch),unsigned(s.tasks.initialized),unsigned(s.tasks.failed),unsigned(s.tasks.exited),unsigned(s.network.state),unsigned(s.network.failure),s.network.allowed?"true":"false",s.network.serving?"true":"false",unsigned(s.storage.profiles),unsigned(s.storage.settings));
            return w.ok?ProfileApiReply{200,w.pos}:ProfileApiReply{507,0};
        }
        if(req.path=="/api/v1/telemetry"){
            LiveTelemetry v{};const bool have=sources_.live&&sources_.live(v);
            AdaptiveRuntimeReport observation{};const bool observed=have&&v.source.adaptive&&sources_.adaptive&&sources_.adaptive(observation);
            if(!telemetryJson(now,have?&v:nullptr,out,cap,observed?&observation:nullptr))return {507,0};
            if(have&&displayFresh(now,v)&&v.committed&&bank_){
                const size_t len=std::strlen(out);BoundedTextWriter w{out,cap,len-1};
                const auto* r=bank_->find(v.selectedId);
                std::string_view name;
                if(v.selectedManual)name="Manual brew";
                else if(r&&r->revision==v.selectedRevision)name={r->name.bytes.data(),r->name.size};
                else if(v.selectedId)name="Selected profile (library changed)";
                else if(v.selectedRevision&&!v.temporaryConsumed)name="Temporary profile";
                w.format(",\"selected_id\":%u,\"selected_revision\":%u,\"selected_name\":\"",unsigned(v.selectedId),unsigned(v.selectedRevision));
                for(char c:name){if(c=='"'||c=='\\')w.append("\\");w.append(std::string_view(&c,1));}
                w.append("\"}");if(!w.ok)return {507,0};
            }
            return {200,std::strlen(out)};
        }
        if(req.path=="/api/v1/shot"){
            TraceSummary s{};if(!sources_.summary||!sources_.summary(s))return {503,0};
            return traceSummaryJson(now,s,out,cap)?ProfileApiReply{200,std::strlen(out)}:ProfileApiReply{507,0};
        }
        auto cursor=req.path.substr(13);auto slash=cursor.find('/');uint64_t id=0,ordinal=0;
        if(slash==std::string_view::npos||!number(cursor.substr(0,slash),id)||!id||!number(cursor.substr(slash+1),ordinal))return {404,0};
        TracePage page{};if(!sources_.page)return {503,0};
        switch(sources_.page(id,ordinal,page)){case TraceRead::Busy:return {503,0};case TraceRead::Missing:return {404,0};case TraceRead::Conflict:return {409,0};case TraceRead::Ok:break;}
        if(page.summary.id!=id||page.first!=ordinal||page.count>TracePageCapacity||ordinal>UINT64_MAX-page.count||page.summary.discarded>UINT64_MAX-page.summary.count||ordinal<page.summary.discarded||ordinal-page.summary.discarded>page.summary.count||page.count>page.summary.count-size_t(ordinal-page.summary.discarded))return {500,0};
        return pageJson(page,out,cap)?ProfileApiReply{200,std::strlen(out)}:ProfileApiReply{507,0};
    }
private:
    static bool number(std::string_view s,uint64_t& result){result=0;if(s.empty()||s.size()>20||(s.size()>1&&s.front()=='0'))return false;for(char c:s){if(c<'0'||c>'9'||result>(UINT64_MAX-unsigned(c-'0'))/10)return false;result=result*10+unsigned(c-'0');}return true;}
    using Writer=BoundedTextWriter;
    static unsigned long long u(uint64_t v){return static_cast<unsigned long long>(v);}
    static bool pageJson(const TracePage& p,char* out,size_t cap){
        Writer w{out,cap};w.format("{\"schema\":1,\"shot_id\":\"%llu\",\"first_ordinal\":\"%llu\",\"next_ordinal\":\"%llu\",\"available_end\":\"%llu\",\"points\":[",u(p.summary.id),u(p.first),u(p.first+p.count),u(p.summary.discarded+p.summary.count));
        for(size_t i=0;i<p.count;++i){const auto& s=p.points[i];char pressure[24],temp[24],flow[24],weight[24],water[24],pump[24],phase[8]="null";const char* heat=(s.flags&TraceHeatKnown)?((s.flags&TraceHeatOn)?"1":"0"):"null";
            jsonNumber(pressure,s.flags&TracePressure,s.pressure);jsonNumber(temp,s.flags&TraceTemp,s.temp);
            const bool e=s.flags&TraceEstimate;jsonNumber(flow,e&&s.flow>=0,s.flow);jsonNumber(weight,e,s.weight);jsonNumber(water,e&&s.water>=0,s.water);
            jsonNumber(pump,(s.flags&TraceDemand)&&s.pump<=100,float(s.pump));if(s.phase!=255)std::snprintf(phase,sizeof phase,"%u",unsigned(s.phase));
            w.format("%s{\"elapsed_us\":%llu,\"pressure_bar\":%s,\"temperature_c\":%s,\"estimated_flow_ml_s\":%s,\"estimated_weight_g\":%s,\"estimated_water_ml\":%s,\"logical_pump_pct\":%s,\"logical_heater_request\":%s,\"phase_index\":%s,\"gap_before\":%s}",i?",":"",u(s.elapsedUs),pressure,temp,flow,weight,water,pump,heat,phase,(s.flags&TraceGap)?"true":"false");
        }
        w.append("]}");return w.ok;
    }
    const MonitorSources sources_;const ProfileLibrary* bank_;
};
}
