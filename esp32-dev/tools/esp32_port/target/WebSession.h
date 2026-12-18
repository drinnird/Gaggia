#pragma once
// Single service-owner session authority. No HTTP listener, credential verifier,
// TLS termination, or actuator authority. Caller must verify TLS and reject
// duplicate security headers. Policy strings must outlive this object.
#include "MonitorApi.h"
#include "CommunityPreviewApi.h"
#include "MachineSettingsApi.h"
#include "WizardUiApi.h"
namespace gaggia::target {
struct WebSessionPolicy {std::string_view authority{},origin{};uint64_t idleUs=0,absoluteUs=0,writeWindowUs=0;uint32_t writes=0;};
struct WebToken {std::array<char,64> text{};std::string_view view()const{return {text.data(),text.size()};}};
struct WebCredentials {WebToken session{},csrf{};};
struct WebRequestSecurity {bool verifiedTls=false;std::string_view authority{},origin{},session{},csrf{};};
// Trusted provider must supply cryptographically random bytes or fail.
using WebEntropy=bool(*)(void*,uint8_t*,size_t);
class WebSessions {
public:
    static constexpr size_t Capacity=4;
    explicit WebSessions(WebSessionPolicy policy):policy_(policy){}
    WebSessions(const WebSessions&)=delete;WebSessions& operator=(const WebSessions&)=delete;
    // Trusted local provisioning only AFTER credential verification.
    bool issueAfterAuthentication(uint64_t now,bool writable,WebEntropy random,void* context,WebCredentials& out){
        out={};if(!advance(now)||!validPolicy()||!random)return false;
        Slot* free=nullptr;for(auto& s:slots_)if(!s.active&&!free)free=&s;if(!free)return false;
        Secret token{},csrf{};
        if(!random(context,token.data(),token.size())||!random(context,csrf.data(),csrf.size())||zero(token)||zero(csrf)||equal(token,csrf)||collision(token)||collision(csrf)){wipe(token);wipe(csrf);return false;}
        free->token=token;free->csrf=csrf;free->issued=free->seen=free->window=now;free->used=0;free->write=writable;free->active=true;
        encode(token,out.session);encode(csrf,out.csrf);wipe(token);wipe(csrf);return true;
    }
    unsigned authorize(const WebRequestSecurity& req,ApiMethod method,uint64_t now,VerifiedAccess& access){
        access={};if(!advance(now)||!validPolicy())return 503;
        if(!req.verifiedTls||req.authority!=policy_.authority)return 403;
        if(!req.origin.empty()&&req.origin!=policy_.origin)return 403;
        Secret token{},csrf{};if(!decode(req.session,token))return 401;
        Slot* s=find(token);wipe(token);if(!s)return 401;
        if(method!=ApiMethod::Get){
            if(!s->write||req.origin!=policy_.origin||!decode(req.csrf,csrf))return 403;
            const bool matches=equal(csrf,s->csrf);wipe(csrf);if(!matches)return 403;
            if(now-s->window>=policy_.writeWindowUs){s->window=now;s->used=0;}
            if(s->used>=policy_.writes)return 429;
            ++s->used;access={true,true,true,true,true};
        }else access={true,true,false,false,false};
        s->seen=now;return 0;
    }
    // Logout changes only the caller's session. Require the same origin and
    // CSRF proof as a write, but do not consume or depend on its edit budget.
    unsigned logout(const WebRequestSecurity& req,uint64_t now){
        if(!advance(now)||!validPolicy())return 503;
        if(!req.verifiedTls||req.authority!=policy_.authority||req.origin!=policy_.origin)return 403;
        Secret token{},csrf{};if(!decode(req.session,token))return 401;
        Slot* s=find(token);wipe(token);if(!s)return 401;
        if(!decode(req.csrf,csrf))return 403;
        const bool matches=equal(csrf,s->csrf);wipe(csrf);if(!matches)return 403;
        clear(*s);return 204;
    }
    bool allowsDashboard(std::string_view host,std::string_view origin)const{return validPolicy()&&host==policy_.authority&&(origin.empty()||origin==policy_.origin);}
    void revokeAll(){for(auto& s:slots_)clear(s);}
    bool revoke(std::string_view bearer){Secret t{};if(!decode(bearer,t))return false;auto* s=find(t);wipe(t);if(!s)return false;clear(*s);return true;}
private:
    using Secret=std::array<uint8_t,32>;
    struct Slot {Secret token{},csrf{};uint64_t issued=0,seen=0,window=0;uint32_t used=0;bool active=false,write=false;};
    bool validPolicy()const {
        if(policy_.authority.empty()||policy_.authority.size()>128||policy_.origin.size()!=8+policy_.authority.size()||policy_.origin.substr(0,8)!="https://"||policy_.origin.substr(8)!=policy_.authority||!policy_.idleUs||policy_.absoluteUs<policy_.idleUs||!policy_.writes||!policy_.writeWindowUs)return false;
        for(char c:policy_.authority)if(!((c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='.'||c=='-'||c==':'||c=='['||c==']'))return false;
        return true;
    }
    bool advance(uint64_t now){if(clockFailed_)return false;if(started_&&now<last_){revokeAll();clockFailed_=true;return false;}started_=true;last_=now;for(auto& s:slots_)if(s.active&&(now-s.issued>=policy_.absoluteUs||now-s.seen>=policy_.idleUs))clear(s);return true;}
    static bool equal(const Secret& a,const Secret& b){volatile unsigned diff=0;for(size_t i=0;i<a.size();++i)diff=diff|unsigned(a[i]^b[i]);return diff==0;}
    static bool zero(const Secret& a){Secret z{};return equal(a,z);}
    static void wipe(Secret& a){volatile uint8_t* p=a.data();for(size_t i=0;i<a.size();++i)p[i]=0;}
    static void clear(Slot& s){wipe(s.token);wipe(s.csrf);s.active=false;s.write=false;s.issued=s.seen=s.window=0;s.used=0;}
    Slot* find(const Secret& t){Slot* match=nullptr;for(auto& s:slots_){const bool eq=equal(t,s.token);if(s.active&&eq)match=&s;}return match;}
    bool collision(const Secret& t)const{bool used=false;for(const auto& s:slots_){const bool a=equal(t,s.token),b=equal(t,s.csrf);used|=s.active&&(a||b);}return used;}
    static void encode(const Secret& s,WebToken& t){constexpr char digits[]="0123456789abcdef";for(size_t i=0;i<s.size();++i){t.text[2*i]=digits[s[i]>>4];t.text[2*i+1]=digits[s[i]&15];}}
    static unsigned nibble(char c){return c>='0'&&c<='9'?unsigned(c-'0'):c>='a'&&c<='f'?unsigned(c-'a'+10):16u;}
    static bool decode(std::string_view text,Secret& s){if(text.size()!=64)return false;unsigned bad=0;for(size_t i=0;i<s.size();++i){unsigned a=nibble(text[2*i]),b=nibble(text[2*i+1]);bad|=(a|b)>>4;s[i]=uint8_t((a<<4)|b);}if(bad){wipe(s);return false;}return true;}
    const WebSessionPolicy policy_;std::array<Slot,Capacity> slots_{};uint64_t last_=0;bool started_=false,clockFailed_=false;
};
class AuthenticatedProfileApi {
public:
    AuthenticatedProfileApi(WebSessions& sessions,ProfileApi& api,const MonitorApi* monitor=nullptr,CommunityPreviewApi* community=nullptr,MachineSettingsApi* settings=nullptr,wizard::WizardUiApi* calibration=nullptr):sessions_(sessions),api_(api),monitor_(monitor),community_(community),settings_(settings),calibration_(calibration){}
    ProfileApiReply handle(const WebRequestSecurity& sec,const ProfileApiRequest& req,uint64_t now,char* output,size_t capacity){VerifiedAccess access{};const auto status=sessions_.authorize(sec,req.method,now,access);if(status)return {status,0};if(calibration_&&wizard::WizardUiApi::handles(req.path))return calibration_->handle(req,access,now,output,capacity);if(settings_&&MachineSettingsApi::handles(req.path))return settings_->handle(req,access,now,output,capacity);if(community_&&req.path==CommunityPreviewApi::Path)return community_->handle(req,access,now,output,capacity);if(monitor_&&MonitorApi::handles(req.path))return monitor_->handle(req,access,now,output,capacity);return api_.handle(req,access,now,output,capacity);}
private: WebSessions& sessions_;ProfileApi& api_;const MonitorApi* monitor_;CommunityPreviewApi* community_;MachineSettingsApi* settings_;wizard::WizardUiApi* calibration_;
};
}
