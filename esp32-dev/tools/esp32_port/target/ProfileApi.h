#pragma once
// Transport-neutral service-owned API. No listener, credential parsing, TLS,
// GPIO, flash or remote start. VerifiedAccess must ONLY originate from a
// trusted transport authenticator, never from request headers/body fields.
#include "ProfileEditor.h"
#include "ProfileSelection.h"
#include <string_view>
namespace gaggia::target {
enum class ApiMethod:uint8_t {Get,Post,Put,Delete};
struct VerifiedAccess {bool authenticated=false,read=false,write=false,sameOrigin=false,csrf=false;};
struct ProfileApiRequest {ApiMethod method=ApiMethod::Get;std::string_view path{},contentType{},body{};};
struct ProfileApiReply {unsigned status=500;size_t length=0;};
struct ProfileApiBudget {uint32_t writes=0;uint64_t windowUs=0;};
struct HmiFavoriteLabels {uint32_t generation=UINT32_MAX;std::array<std::array<char,17>,ProfileLibrary::FavoriteCount> names{};};
class ProfileApi {
public:
    static constexpr size_t MaxPath=128,MutationReplyCapacity=256;
    static constexpr size_t MaxCatalogReplyBytes=256+CatalogPage::Capacity*(2*ProfileName::Capacity+96);
    ProfileApi(ProfileLibrary& bank,ProfileSelection& selection,PhaseLimits limits,ProfileApiBudget budget):bank_(bank),editor_(bank,limits),selection_(selection),budget_(budget),limits_(limits){}
    // Restricted interface-only operations: library edits remain RAM-only in
    // the locked composition. Never include selection, manual or stop routes.
    static bool interfaceAction(const ProfileApiRequest& req){
        if(req.method==ApiMethod::Post&&(req.path=="/api/v1/community/preview"||req.path=="/api/v1/community/convert"||req.path=="/api/v1/wifi/scan"))return true;
        Route r{};if(!parse(req.path,r))return false;
        return (r.kind==Kind::Create&&req.method==ApiMethod::Post)||
            (r.kind==Kind::Detail&&(req.method==ApiMethod::Put||req.method==ApiMethod::Delete))||
            (r.kind==Kind::Favorite&&req.method==ApiMethod::Put);
    }
    void configureLimits(PhaseLimits limits){limits_=limits;editor_.configureLimits(limits);} // prelaunch owner only
    // Service-owner periodic call, independent of client connections. The API
    // is the sole submitter/receipt collector for this mailbox while in use.
    void pollSelection(){
        if(!pending_&&!localPending_)return;
        SelectionReceipt r{};if(!selection_.take(r))return;
        if(localPending_){localReceipt_=r.ticket==localPending_?r:SelectionReceipt{};localPending_=0;return;}
        if(r.ticket==pending_)last_=r;else last_={};
        pending_=0;
    }
    // Local read-only projection. HMI accepts a deliberately small printable
    // ASCII subset; unrepresentable names show a slot identifier, not raw input.
    HmiFavoriteLabels localFavoriteLabels()const{
        HmiFavoriteLabels out{};out.generation=bank_.generation();
        for(size_t i=0;i<out.names.size();++i){auto& dest=out.names[i];const auto* r=bank_.find(bank_.favorite(i));
            if(!r){std::memcpy(dest.data(),"Empty",5);continue;}
            bool safe=r->name.size<=16;for(size_t j=0;j<r->name.size&&safe;++j){const auto c=static_cast<unsigned char>(r->name.bytes[j]);safe=c>=32&&c<=126&&c!='"'&&c!='\\';}
            if(safe)std::memcpy(dest.data(),r->name.bytes.data(),r->name.size);
            else {std::memcpy(dest.data(),"Profile ",8);dest[8]=char('1'+i);}
        }return out;
    }
    // Trusted local service owner only. Same revision-checked mailbox as
    // web selection; independent receipts, no fabricated HTTP credentials.
    ProfileResult submitLocalFavorite(uint32_t generation,size_t slot,uint32_t& ticket){
        ticket=0;pollSelection();
        if(pending_||localPending_||localReceipt_.ticket)return ProfileResult::Busy;
        if(generation!=bank_.generation())return ProfileResult::Conflict;
        if(slot>=ProfileLibrary::FavoriteCount)return ProfileResult::Invalid;
        const auto* record=bank_.find(bank_.favorite(slot));if(!record)return ProfileResult::Missing;
        const auto r=selection_.submit(bank_,generation,record->id,record->revision,ticket);
        if(r==ProfileResult::Ok)localPending_=ticket;
        return r;
    }
    // Full local catalog, rather than favorite slots. No mutation or start.
    uint32_t localGeneration()const{return bank_.generation();}
    ProfileResult localCatalog(uint32_t generation,size_t offset,CatalogPage& out)const{return catalogPage(bank_,generation,offset,out);}
    ProfileResult submitLocalProfile(uint32_t generation,uint32_t id,uint32_t revision,uint32_t& ticket){
        ticket=0;pollSelection();
        if(pending_||localPending_||localReceipt_.ticket)return ProfileResult::Busy;
        const auto r=selection_.submit(bank_,generation,id,revision,ticket);
        if(r==ProfileResult::Ok)localPending_=ticket;
        return r;
    }
    ProfileResult submitLocalManual(bool pressure,float target,float restriction,uint32_t& ticket){
        ticket=0;pollSelection();
        if(pending_||localPending_||localReceipt_.ticket)return ProfileResult::Busy;
        const auto r=pressure?selection_.submitManualPressure(target,restriction,ticket):selection_.submitManual(target,restriction,ticket);
        if(r==ProfileResult::Ok)localPending_=ticket;
        return r;
    }
    // Caller must have authenticated and validated the immutable RAM draft.
    ProfileResult submitTemporary(const Program& program,uint32_t revision,uint32_t& ticket){
        ticket=0;pollSelection();if(pending_||localPending_||localReceipt_.ticket)return ProfileResult::Busy;
        const auto r=selection_.submitTemporary(program,revision,ticket);if(r==ProfileResult::Ok){pending_=ticket;last_={};}return r;
    }
    ProfileResult submitLocalTemporary(const Program& program,uint32_t revision,uint32_t& ticket){
        ticket=0;pollSelection();if(pending_||localPending_||localReceipt_.ticket)return ProfileResult::Busy;
        const auto r=selection_.submitTemporary(program,revision,ticket);if(r==ProfileResult::Ok)localPending_=ticket;return r;
    }
    ProfileResult submitLocalStop(AutoStopMode mode,uint32_t value,uint64_t now,uint32_t& ticket){
        ticket=0;pollSelection();if(pending_||localPending_||localReceipt_.ticket)return ProfileResult::Busy;
        const auto r=selection_.submitStop(mode,value,now,ticket);if(r==ProfileResult::Ok)localPending_=ticket;return r;
    }
    bool takeLocalReceipt(SelectionReceipt& out){pollSelection();if(!localReceipt_.ticket)return false;out=localReceipt_;localReceipt_={};return true;}
    ProfileApiReply handle(const ProfileApiRequest& req,const VerifiedAccess& access,uint64_t now,char* output,size_t capacity){
        if(!access.authenticated)return error(401);
        pollSelection(); // service owner only; also collect before the next authenticated request
        if(!access.read)return error(403);
        if(req.path.size()>MaxPath)return error(414);
        Route route{};if(!parse(req.path,route))return error(404);
        const bool get=req.method==ApiMethod::Get;
        if(!allowed(route.kind,req.method))return error(405);
        if(!get&&(!access.write||!access.sameOrigin||!access.csrf))return error(403);
        if(req.body.size()>NativeProfileJson::MaxBytes)return error(413);
        const bool recipeBody=(route.kind==Kind::Create&&req.method==ApiMethod::Post)||(route.kind==Kind::Detail&&req.method==ApiMethod::Put);
        if(recipeBody){if(req.contentType!="application/json")return error(415);if(req.body.empty())return error(400);}
        else if(!req.body.empty())return error(400);
        if(!output||!capacity)return error(507);
        if(!get){
            // Ensure a mutation can always return a complete receipt. No
            // state changes if the caller's response buffer is insufficient.
            if(capacity<MutationReplyCapacity)return error(507);
            const unsigned status=admit(now);if(status)return error(status);
        }
        Writer w{output,capacity};
        switch(route.kind){
        case Kind::Generation:w.put("{\"generation\":");w.num(bank_.generation());w.put("}");return finish(w,200);
        case Kind::Catalog:{CatalogPage page{};auto s=catalogPage(bank_,route.a,route.b,page);if(s!=ProfileResult::Ok)return error(map(s));
            w.put("{\"generation\":");w.num(page.generation);w.put(",\"offset\":");w.num(page.offset);w.put(",\"total\":");w.num(page.total);if(page.factoryCount){w.put(",\"factory_count\":");w.num(page.factoryCount);}w.put(",\"favorites\":[");
            for(size_t i=0;i<page.favorites.size();++i){if(i)w.ch(',');w.num(page.favorites[i]);}
            w.put("],\"entries\":[");for(size_t i=0;i<page.count;++i){if(i)w.ch(',');const auto& e=page.entries[i];w.put("{\"id\":");w.num(e.id);w.put(",\"revision\":");w.num(e.revision);w.put(",\"name\":");w.name(e.name);w.put(",\"phases\":");w.num(e.phases);w.ch('}');}w.put("]}");return finish(w,200);}
        case Kind::Create:return edit(w,editor_.create(route.a,req.body.data(),req.body.size()),201);
        case Kind::Detail:
            if(get){size_t n=0;auto r=editor_.exportRecipe(route.a,route.b,route.c,output,capacity,n);return {map(r.status),n};}
            if(req.method==ApiMethod::Put)return edit(w,editor_.replace(route.a,route.b,route.c,req.body.data(),req.body.size()),200);
            return edit(w,editor_.erase(route.a,route.b,route.c),200);
        case Kind::Favorite:return edit(w,editor_.favorite(route.a,route.b,route.c),200);
        case Kind::Select:{if(pending_||localPending_)return error(409);uint32_t ticket=0;auto r=selection_.submit(bank_,route.a,route.b,route.c,ticket);if(r!=ProfileResult::Ok)return error(map(r));pending_=ticket;last_={};w.put("{\"ticket\":");w.num(ticket);w.put(",\"state\":\"pending\"}");return finish(w,202);}
        case Kind::Manual:case Kind::StopArm:{
            if(pending_||localPending_||localReceipt_.ticket)return error(409);
            uint32_t ticket=0;ProfileResult r=ProfileResult::Invalid;
            if(route.kind==Kind::Manual){
                if(route.a>1||!route.b||!route.c)return error(400);
                const float target=float(route.b)/10.f,restriction=float(route.c)/10.f;
                const float maxTarget=route.a?limits_.pressure:limits_.flow,maxRestriction=route.a?limits_.flow:limits_.pressure;
                if(!std::isfinite(maxTarget)||!std::isfinite(maxRestriction)||target>maxTarget||restriction>maxRestriction)return error(400);
                r=route.a?selection_.submitManualPressure(target,restriction,ticket):selection_.submitManual(target,restriction,ticket);
            }else{
                if(route.a>unsigned(AutoStopMode::Volume))return error(400);
                if((route.a==unsigned(AutoStopMode::Time)&&uint64_t(route.b)*1000>limits_.timeMs)||(route.a==unsigned(AutoStopMode::Volume)&&(!std::isfinite(limits_.water)||double(route.b)>limits_.water)))return error(400);
                r=selection_.submitStop(static_cast<AutoStopMode>(route.a),route.b,now,ticket);
            }
            if(r!=ProfileResult::Ok)return error(map(r));
            pending_=ticket;last_={};w.put("{\"ticket\":");w.num(ticket);w.put(",\"state\":\"pending\"}");return finish(w,202);
        }
        case Kind::Receipt:
            if(route.a&&route.a==pending_){w.put("{\"ticket\":");w.num(route.a);w.put(",\"state\":\"pending\"}");return finish(w,200);}
            if(!route.a||route.a!=last_.ticket)return error(404);
            w.put("{\"ticket\":");w.num(last_.ticket);w.put(",\"id\":");w.num(last_.recipe.id);w.put(",\"revision\":");w.num(last_.recipe.revision);w.put(",\"state\":\"");w.put(last_.result==SelectionResult::Applied?"applied":last_.result==SelectionResult::Busy?"busy":"invalid");w.put("\"}");return finish(w,200);
        }
        return error(500);
    }
private:
    friend class LegacyHmiProfileAccess; // reference regression only; no runtime member or route
    enum class Kind:uint8_t {Generation,Catalog,Create,Detail,Favorite,Select,Receipt,Manual,StopArm};
    struct Route{Kind kind=Kind::Generation;uint32_t a=0,b=0,c=0;};
    static bool number(std::string_view s,uint32_t& out){out=0;if(s.empty()||s.size()>10||(s.size()>1&&s.front()=='0'))return false;for(char ch:s){if(ch<'0'||ch>'9'||out>(UINT32_MAX-unsigned(ch-'0'))/10)return false;out=out*10+unsigned(ch-'0');}return true;}
    static bool parse(std::string_view path,Route& r){
        constexpr std::string_view prefix="/api/v1/";if(path.substr(0,prefix.size())!=prefix)return false;path.remove_prefix(prefix.size());
        std::array<std::string_view,4> parts{};size_t n=0;
        while(!path.empty()){if(n==parts.size())return false;const auto slash=path.find('/');parts[n++]=path.substr(0,slash);if(parts[n-1].empty())return false;if(slash==std::string_view::npos)break;path.remove_prefix(slash+1);if(path.empty())return false;}
        if(!n)return false;
        for(size_t i=1;i<n;++i){uint32_t* fields[]={&r.a,&r.b,&r.c};if(!number(parts[i],*fields[i-1]))return false;}
        if(parts[0]=="catalog"&&n==1)r.kind=Kind::Generation;
        else if(parts[0]=="catalog"&&n==3)r.kind=Kind::Catalog;
        else if(parts[0]=="profiles"&&n==2)r.kind=Kind::Create;
        else if(parts[0]=="profiles"&&n==4)r.kind=Kind::Detail;
        else if(parts[0]=="favorites"&&n==4)r.kind=Kind::Favorite;
        else if(parts[0]=="select"&&n==4)r.kind=Kind::Select;
        else if(parts[0]=="selection"&&n==2)r.kind=Kind::Receipt;
        else if(parts[0]=="manual"&&n==4)r.kind=Kind::Manual;
        else if(parts[0]=="stop-arm"&&n==3)r.kind=Kind::StopArm;
        else return false;
        return true;
    }
    static bool allowed(Kind k,ApiMethod m){switch(k){case Kind::Generation:case Kind::Catalog:case Kind::Receipt:return m==ApiMethod::Get;case Kind::Create:case Kind::Select:case Kind::Manual:case Kind::StopArm:return m==ApiMethod::Post;case Kind::Favorite:return m==ApiMethod::Put;case Kind::Detail:return m==ApiMethod::Get||m==ApiMethod::Put||m==ApiMethod::Delete;}return false;}
    unsigned admit(uint64_t now){
        if(!budget_.writes||!budget_.windowUs)return 503;
        if(started_&&now<lastTime_)return 503;
        lastTime_=now;if(!started_||now-windowStart_>=budget_.windowUs){started_=true;windowStart_=now;used_=0;}
        if(used_>=budget_.writes)return 429;
        ++used_;return 0;
    }
    struct Writer{char* out;size_t capacity,pos=0;bool ok=true;
        void ch(char c){if(!ok||pos==capacity){ok=false;return;}out[pos++]=c;}
        void put(const char* s){while(*s&&ok)ch(*s++);}
        void num(uint32_t v){char b[10];size_t n=0;do{b[n++]=char('0'+v%10);v/=10;}while(v);while(n)ch(b[--n]);}
        void name(const ProfileName& n){ch('"');for(size_t i=0;i<n.size;++i){char c=n.bytes[i];if(c=='"'||c=='\\')ch('\\');ch(c);}ch('"');}
    };
    static ProfileApiReply finish(const Writer& w,unsigned status){return w.ok?ProfileApiReply{status,w.pos}:error(507);}
    static ProfileApiReply error(unsigned s){return {s,0};}
    static unsigned map(EditStatus s){switch(s){case EditStatus::Ok:return 200;case EditStatus::Conflict:case EditStatus::Busy:return 409;case EditStatus::Missing:return 404;case EditStatus::Invalid:return 400;case EditStatus::TooLarge:return 413;case EditStatus::NoSpace:case EditStatus::Full:case EditStatus::Exhausted:return 507;}return 500;}
    static unsigned map(ProfileResult s){switch(s){case ProfileResult::Ok:return 200;case ProfileResult::Conflict:case ProfileResult::Busy:return 409;case ProfileResult::Missing:return 404;case ProfileResult::Invalid:return 400;case ProfileResult::Full:case ProfileResult::Exhausted:return 507;}return 500;}
    static ProfileApiReply edit(Writer& w,EditReceipt r,unsigned success){w.put("{\"generation\":");w.num(r.generation);w.put(",\"id\":");w.num(r.id);w.put(",\"revision\":");w.num(r.revision);w.ch('}');return finish(w,r.status==EditStatus::Ok?success:map(r.status));}
    ProfileLibrary& bank_;ProfileEditor editor_;ProfileSelection& selection_;const ProfileApiBudget budget_;PhaseLimits limits_;
    uint64_t windowStart_=0,lastTime_=0;uint32_t used_=0,pending_=0;bool started_=false;SelectionReceipt last_{},localReceipt_{};uint32_t localPending_=0;
};
}
