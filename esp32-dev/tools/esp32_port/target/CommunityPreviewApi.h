#pragma once
// Service-only authenticated preview and native conversion. No repository,
// selection, flash or actuator authority. Single service owner, bounded scratch.
#include "ProfileApi.h"
#include "Gen3Compatibility.h"
#include "BoundedTextWriter.h"
namespace gaggia::target {
class CommunityPreviewApi {
public:
    // Terminator, longest labels, integer fields, quoted maximum numeric spans.
    static constexpr size_t MaxReplyBytes=256+Gen3ProfilePreview::MaxNumberToken+Gen3Preview::Capacity*(132+2*Gen3ProfilePreview::MaxNumberToken);
    static constexpr std::string_view Path="/api/v1/community/preview";
    static constexpr std::string_view ConvertPath="/api/v1/community/convert";
    explicit CommunityPreviewApi(Gen3ScreenPolicy policy):policy_(policy){}
    CommunityPreviewApi(const CommunityPreviewApi&)=delete;
    CommunityPreviewApi& operator=(const CommunityPreviewApi&)=delete;
    bool configureLimits(PhaseLimits limits){if(started_)return false;limits_=limits;return true;}
    ProfileApiReply handle(const ProfileApiRequest& req,const VerifiedAccess& access,uint64_t now,char* output,size_t cap){
        if(!access.authenticated)return {401,0};
        if(req.path!=Path&&req.path!=ConvertPath)return {404,0};
        if(req.method!=ApiMethod::Post)return {405,0};
        if(!access.read||!access.write||!access.sameOrigin||!access.csrf)return {403,0};
        if(req.contentType!="application/json")return {415,0};
        if(req.body.size()>Gen3ProfilePreview::MaxBytes)return {413,0};
        if(req.body.empty())return {400,0};
        if(!output||!cap)return {507,0};
        output[0]=0;
        if(!policy_.valid()||(started_&&now<last_))return {503,0};
        // A service-wide admission interval, including invalid documents. This
        // is not a timing guarantee or a machine-control deadline.
        if(started_&&now-last_<1000000)return {429,0};
        started_=true;last_=now;
        if(req.path==ConvertPath){
            // Bound conversion by both the existing screening policy and the
            // native engine envelope. This route neither selects nor saves.
            const auto limits=limits_;
            NativeRecipe recipe{};
            if(!Gen3Compatibility::convert(req.body.data(),req.body.size(),policy_,limits,preview_,recipe))return {422,0};
            size_t written=0;const auto result=NativeProfileJson::encode(recipe,limits,output,cap,written);
            return result==NativeJsonResult::Ok?ProfileApiReply{200,written}:ProfileApiReply{507,0};
        }
        const auto report=Gen3Compatibility::analyze(req.body.data(),req.body.size(),policy_,preview_);
        const char* screening=nullptr;
        switch(report.screening){
        case Gen3ScreenResult::Invalid:return {400,0};
        case Gen3ScreenResult::TooLarge:return {413,0};
        case Gen3ScreenResult::InvalidPolicy:return {503,0};
        case Gen3ScreenResult::PreviewOnly:screening="within_preview_envelope";break;
        case Gen3ScreenResult::OutsidePolicy:screening="outside_preview_envelope";break;
        case Gen3ScreenResult::Unsupported:screening="unsupported";break;
        }
        Writer w{{output,cap}};
        w.append("{\"schema\":1,\"executable\":false,\"screening\":\"");w.append(screening);w.append("\",\"profile_gaps\":");w.num(report.profile);
        w.append(",\"issues\":");w.num(preview_.issues);w.append(",\"phase_count\":");w.num(uint32_t(report.phases));w.append(",\"active_phases\":");w.num(uint32_t(report.activePhases));
        w.append(",\"temperature_token\":");w.token(req.body,preview_.temperature);w.append(",\"phases\":[");
        for(size_t i=0;i<report.phases;++i){const auto& p=preview_.phases[i];if(i)w.append(",");w.append("{\"type\":\"");w.append(p.type==Gen3Type::Flow?"FLOW":p.type==Gen3Type::Pressure?"PRESSURE":"MANUAL");w.append("\",\"skip\":");w.append(p.skip<0?"null":p.skip?"true":"false");
            w.append(",\"curve\":");if(!p.targetPresent)w.append("null");else{constexpr const char* names[]={"\"INSTANT\"","\"LINEAR\"","\"EASE_IN\"","\"EASE_OUT\"","\"EASE_IN_OUT\""};w.append(names[unsigned(p.curve)]);}
            w.append(",\"start_token\":");w.token(req.body,p.target[0]);w.append(",\"end_token\":");w.token(req.body,p.target[1]);w.append(",\"gaps\":");w.num(report.phase[i]);w.append(",\"issues\":");w.num(p.issues);w.append("}");
        }
        w.append("]}");return w.ok?ProfileApiReply{200,w.pos}:ProfileApiReply{507,0};
    }
private:
    struct Writer:BoundedTextWriter {
        void num(uint32_t n){char b[11];size_t i=sizeof b;do{b[--i]=char('0'+n%10);n/=10;}while(n);append({b+i,sizeof b-i});}
        // Only structural-parser-validated numeric spans; quote to preserve the
        // exact decimal token, including missing vs zero and exponent spelling.
        void token(std::string_view bytes,const Gen3Number& n){if(!n.wire.present()){append("null");return;}append("\"");append(bytes.substr(n.wire.offset,n.wire.length));append("\"");}
    };
    PhaseLimits limits_{12,12,100,200,180000,85,98};
    const Gen3ScreenPolicy policy_;Gen3Preview preview_{};uint64_t last_=0;bool started_=false;
};
}
