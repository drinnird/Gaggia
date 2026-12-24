#pragma once
// Optional service-owned RAM draft API. Optional one-shot selection; no start, GPIO or flash.
// Service-owner composition must explicitly supply the selection API.
#include "ProfileApi.h"
#include "../profile_security/temporary_native_draft.h"
namespace gaggia::target {
class TemporaryProfileApi {
public:
    TemporaryProfileApi(ProfileLibrary& library,PhaseLimits limits,ProfileApi* selection=nullptr):library_(library),draft_(limits),limits_(limits),selection_(selection){}
    bool configureLimits(PhaseLimits limits){if(started_||!draft_.configureLimits(limits))return false;limits_=limits;return true;}
    static bool handles(std::string_view p){return p=="/api/v1/draft"||p.substr(0,14)=="/api/v1/draft/"||p.substr(0,19)=="/api/v1/draft-save/"||p.substr(0,21)=="/api/v1/draft-select/";}
    ProfileApiReply handle(const ProfileApiRequest& req,const VerifiedAccess& access,uint64_t now,char* out,size_t cap){
        if(!access.authenticated)return {401,0};
        if(!access.read)return {403,0};
        const bool status=req.path=="/api/v1/draft";
        const bool save=req.path.substr(0,19)=="/api/v1/draft-save/";
        const bool select=req.path.substr(0,21)=="/api/v1/draft-select/";
        uint32_t revision=0,generation=0;
        if(!status){
            if(!handles(req.path))return {404,0};
            auto tail=req.path.substr(save?19:select?21:14);
            if(save){auto slash=tail.find('/');if(slash==tail.npos||!number(tail.substr(0,slash),revision)||!number(tail.substr(slash+1),generation))return {404,0};}
            else if(!number(tail,revision))return {404,0};
        }
        const auto method=req.method;const bool get=method==ApiMethod::Get;
        if((status&&!get)||((save||select)&&method!=ApiMethod::Post)||(!status&&!save&&!select&&method!=ApiMethod::Get&&method!=ApiMethod::Put&&method!=ApiMethod::Delete))return {405,0};
        if(!get&&(!access.write||!access.sameOrigin||!access.csrf))return {403,0};
        if(req.body.size()>NativeProfileJson::MaxBytes)return {413,0};
        if(method==ApiMethod::Put){if(req.contentType!="application/json")return {415,0};if(req.body.empty())return {400,0};}
        else if(!req.body.empty())return {400,0};
        if(!out||!cap)return {507,0};
        if(!get){if(cap<ProfileApi::MutationReplyCapacity)return {507,0};if(started_&&now<last_)return {503,0};if(started_&&now-last_<1000000)return {429,0};started_=true;last_=now;}
        if(status)return state(out,cap,200);
        if(select){if(!selection_)return {404,0};NativeRecipe recipe{};auto r=draft_.snapshot(revision,recipe);if(r!=ProfileResult::Ok)return {map(r),0};
            uint32_t ticket=0;r=selection_->submitTemporary(recipe.program,revision,ticket);if(r!=ProfileResult::Ok)return {map(r),0};return formatted(out,cap,202,"{\"ticket\":%u,\"state\":\"pending\"}",ticket);
        }
        if(save){uint32_t id=0;const auto r=draft_.copyToLibrary(revision,library_,generation,id);if(r!=ProfileResult::Ok)return {map(r),0};
            // Receipt is resident-memory only. The existing journal owner is
            // responsible for committing and reporting verified durability.
            return formatted(out,cap,201,"{\"generation\":%u,\"id\":%u,\"revision\":1,\"durable\":false}",library_.generation(),id);}
        if(get){NativeRecipe recipe{};const auto r=draft_.snapshot(revision,recipe);if(r!=ProfileResult::Ok)return {map(r),0};size_t n=0;return NativeProfileJson::encode(recipe,limits_,out,cap,n)==NativeJsonResult::Ok?ProfileApiReply{200,n}:ProfileApiReply{507,0};}
        const auto r=method==ApiMethod::Put?draft_.replace(revision,req.body.data(),req.body.size()):draft_.discard(revision);
        return r==ProfileResult::Ok?state(out,cap,200):ProfileApiReply{map(r),0};
    }
private:
    static bool number(std::string_view s,uint32_t& n){n=0;if(s.empty()||s.size()>10||(s.size()>1&&s.front()=='0'))return false;for(char c:s){if(c<'0'||c>'9'||n>(UINT32_MAX-unsigned(c-'0'))/10)return false;n=n*10+unsigned(c-'0');}return true;}
    static unsigned map(ProfileResult r){switch(r){case ProfileResult::Ok:return 200;case ProfileResult::Conflict:case ProfileResult::Busy:return 409;case ProfileResult::Missing:return 404;case ProfileResult::Invalid:return 400;case ProfileResult::Full:case ProfileResult::Exhausted:return 507;}return 500;}
    template<class... T>static ProfileApiReply formatted(char* out,size_t cap,unsigned status,const char* format,T... values){const int n=std::snprintf(out,cap,format,values...);return n>=0&&size_t(n)<cap?ProfileApiReply{status,size_t(n)}:ProfileApiReply{507,0};}
    ProfileApiReply state(char* out,size_t cap,unsigned status)const{return formatted(out,cap,status,"{\"revision\":%u,\"present\":%s,\"persistent\":false}",draft_.revision(),draft_.present()?"true":"false");}
    ProfileLibrary& library_;gaggia::profile_research::TemporaryNativeDraft draft_;PhaseLimits limits_;ProfileApi* selection_;uint64_t last_=0;bool started_=false;
};
}
