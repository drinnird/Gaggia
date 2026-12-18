#include "WebHeaders.h"
#include <cassert>
#include <iostream>
#include <random>
#include <string>
using namespace gaggia::target;
constexpr WebSessionPolicy policy{"gaggia.local","https://gaggia.local",100,500,40,2};
using M=ApiMethod;
struct Entropy {std::mt19937 rng{91};bool fail=false,repeat=false;static bool get(void* context,uint8_t* out,size_t n){auto& e=*static_cast<Entropy*>(context);if(e.fail)return false;for(size_t i=0;i<n;++i)out[i]=e.repeat?42:uint8_t(e.rng());return true;}};
static WebRequestSecurity req(const WebCredentials& c){return {true,policy.authority,policy.origin,c.session.view(),c.csrf.view()};}
static unsigned auth(WebSessions& s,const WebRequestSecurity& r,M m,uint64_t now){VerifiedAccess a{};auto code=s.authorize(r,m,now,a);if(code)assert(!a.authenticated&&!a.read&&!a.write&&!a.sameOrigin&&!a.csrf);else assert(a.authenticated&&a.read&&(m==M::Get?!a.write:a.write&&a.csrf&&a.sameOrigin));return code;}
static void lifecycle(){
    WebSessions s(policy);Entropy e;WebCredentials a{},b{},c{},d{},x{};
    assert(s.issueAfterAuthentication(0,true,Entropy::get,&e,a));assert(s.issueAfterAuthentication(0,false,Entropy::get,&e,b));assert(s.issueAfterAuthentication(0,true,Entropy::get,&e,c));assert(s.issueAfterAuthentication(0,true,Entropy::get,&e,d));assert(!s.issueAfterAuthentication(0,true,Entropy::get,&e,x));
    assert(auth(s,req(b),M::Get,1)==0&&auth(s,req(b),M::Post,2)==403);
    assert(auth(s,req(a),M::Post,2)==0&&auth(s,req(a),M::Put,3)==0&&auth(s,req(a),M::Delete,4)==429);
    assert(auth(s,req(c),M::Post,4)==0);
    assert(auth(s,req(a),M::Post,40)==0);
    assert(s.revoke(a.session.view())&&!s.revoke(a.session.view()));assert(auth(s,req(a),M::Get,41)==401);
    assert(s.issueAfterAuthentication(41,true,Entropy::get,&e,x));assert(auth(s,req(x),M::Get,90)==0);
    assert(auth(s,req(b),M::Get,101)==401);
    for(uint64_t t=150;t<541;t+=60)assert(auth(s,req(x),M::Get,t)==0);
    assert(auth(s,req(x),M::Get,541)==401);
    s.revokeAll();assert(auth(s,req(c),M::Get,542)==401);
    assert(s.issueAfterAuthentication(542,true,Entropy::get,&e,a));assert(auth(s,req(a),M::Get,541)==503);assert(!s.issueAfterAuthentication(543,true,Entropy::get,&e,x));
}
static void security(){
    WebSessions s(policy);Entropy e;WebCredentials a{},b{},x{};e.fail=true;assert(!s.issueAfterAuthentication(0,true,Entropy::get,&e,a));e.fail=false;e.repeat=true;assert(!s.issueAfterAuthentication(0,true,Entropy::get,&e,a));e.repeat=false;
    assert(s.issueAfterAuthentication(0,true,Entropy::get,&e,a));assert(s.issueAfterAuthentication(0,true,Entropy::get,&e,b));
    for(auto origin:{"http://gaggia.local","https://evil.test","https://gaggia.local.evil.test","null","https://gaggia.local/"}){auto r=req(a);r.origin=origin;assert(auth(s,r,M::Get,1)==403&&auth(s,r,M::Post,1)==403);}
    auto r=req(a);r.origin={};assert(auth(s,r,M::Post,1)==403&&auth(s,r,M::Get,1)==0);r=req(a);r.verifiedTls=false;assert(auth(s,r,M::Get,1)==403);r=req(a);r.authority="evil.test";assert(auth(s,r,M::Get,1)==403);
    r=req(a);r.csrf=b.csrf.view();assert(auth(s,r,M::Post,1)==403);r.csrf=a.session.view();assert(auth(s,r,M::Post,1)==403);r=req(a);r.session=a.csrf.view();assert(auth(s,r,M::Get,1)==401);
    std::mt19937 rng(37);for(unsigned i=0;i<10000;++i){std::string token(a.session.view());token[rng()%64]='x';r=req(a);r.session=token;assert(auth(s,r,M::Get,2)==401);}
    for(unsigned i=0;i<64;++i){std::string token(a.session.view());token[i]=token[i]=='0'?'1':'0';r=req(a);r.session=token;assert(auth(s,r,M::Get,2)==401);}
    r=req(a);r.csrf=b.csrf.view();assert(auth(s,r,M::Post,99)==403);assert(auth(s,req(a),M::Get,101)==401);
    WebSessions bad({"gaggia.local","http://gaggia.local",100,500,40,2});assert(!bad.issueAfterAuthentication(0,true,Entropy::get,&e,x));assert(auth(bad,req(b),M::Get,0)==503);
}
static void api(){
    constexpr PhaseLimits limits{12,12,100,200,180000};ProfileLibrary bank(limits);ProfileSelection select;ProfileApi api(bank,select,limits,{100,1000});WebSessions sessions(policy);AuthenticatedProfileApi service(sessions,api);Entropy e;WebCredentials a{},b{};assert(sessions.issueAfterAuthentication(0,true,Entropy::get,&e,a));assert(sessions.issueAfterAuthentication(0,false,Entropy::get,&e,b));
    NativeRecipe recipe{};assert(recipe.name.assign("Double",6));recipe.program.count=1;recipe.program.phases[0].end=2;recipe.program.phases[0].stop.timeMs=30000;
    std::array<char,16384> body{},out{};size_t n=0;assert(NativeProfileJson::encode(recipe,limits,body.data(),body.size(),n)==NativeJsonResult::Ok);
    ProfileApiRequest create{M::Post,"/api/v1/profiles/0","application/json",{body.data(),n}};
    auto call=[&](WebRequestSecurity r,ProfileApiRequest q,uint64_t t){return service.handle(r,q,t,out.data(),out.size()).status;};
    assert(call(req(b),create,1)==403&&!bank.count());auto r=req(a);r.csrf={};assert(call(r,create,2)==403&&!bank.count());assert(call(req(a),create,3)==201&&bank.count()==1);assert(call(req(b),{M::Get,"/api/v1/catalog"},4)==200);
    assert(call(req(a),{M::Post,"/api/v1/select/1/1/1"},5)==202);assert(call(req(a),{M::Post,"/api/v1/start"},45)==404);assert(bank.count()==1&&bank.generation()==1);sessions.revokeAll();assert(call(req(a),create,46)==401);
}
static void headers(){
    constexpr PhaseLimits limits{12,12,100,200,180000};ProfileLibrary bank(limits);ProfileSelection select;ProfileApi api(bank,select,limits,{100,1000});WebSessions sessions(policy);AuthenticatedProfileApi service(sessions,api);HeaderAuthenticatedProfileApi ingress(service);Entropy e;WebCredentials a{};assert(sessions.issueAfterAuthentication(0,true,Entropy::get,&e,a));
    std::string bearer="Bearer "+std::string(a.session.view());std::array<WebHeader,6> h{{{"Host",policy.authority},{"oRiGiN",policy.origin},{"AUTHORIZATION",bearer},{"X-CSRF-Token",a.csrf.view()},{"Content-Type","application/json"},{"User-Agent","browser"}}};
    WebRequestSecurity sec{};std::string_view type{};assert(WebHeaders::extract(true,h.data(),h.size(),sec,type)==0&&type=="application/json"&&sec.session==a.session.view());
    for(size_t i=0;i<5;++i){auto copy=h;copy[5]=copy[i];assert(WebHeaders::extract(true,copy.data(),copy.size(),sec,type)==400&&!sec.verifiedTls);}
    auto copy=h;copy[2]={"Cookie",bearer};assert(WebHeaders::extract(true,copy.data(),copy.size(),sec,type)==401);
    copy=h;copy[2]={"X-Forwarded-Authorization",bearer};assert(WebHeaders::extract(true,copy.data(),copy.size(),sec,type)==401);
    copy=h;copy[5]={"X-Test","line\r\nHost: evil"};assert(WebHeaders::extract(true,copy.data(),copy.size(),sec,type)==400);
    copy=h;copy[5]={"Host ","gaggia.local"};assert(WebHeaders::extract(true,copy.data(),copy.size(),sec,type)==400);
    copy=h;copy[0]={"Host",""};assert(WebHeaders::extract(true,copy.data(),copy.size(),sec,type)==400);
    assert(WebHeaders::extract(false,h.data(),h.size(),sec,type)==403);assert(WebHeaders::extract(true,h.data(),33,sec,type)==431);
    std::string big(1025,'x');copy=h;copy[5]={"X-Test",big};assert(WebHeaders::extract(true,copy.data(),copy.size(),sec,type)==431);
    NativeRecipe recipe{};assert(recipe.name.assign("Double",6));recipe.program.count=1;recipe.program.phases[0].end=2;recipe.program.phases[0].stop.timeMs=30000;std::array<char,16384> body{},out{};size_t n=0;assert(NativeProfileJson::encode(recipe,limits,body.data(),body.size(),n)==NativeJsonResult::Ok);
    auto call=[&](const auto& hdr){return ingress.handle(true,hdr.data(),hdr.size(),M::Post,"/api/v1/profiles/0",{body.data(),n},1,out.data(),out.size()).status;};
    copy=h;copy[5]={"origin","https://evil.test"};assert(call(copy)==400&&!bank.count());copy=h;copy[1].value="https://evil.test";assert(call(copy)==403&&!bank.count());copy=h;copy[3].value="";assert(call(copy)==403&&!bank.count());assert(call(h)==201&&bank.count()==1);
    std::cout<<"HTTP security header bounds, duplicate headers, injection, alternate credentials and authenticated profile creation passed.\n";
}
int main(){lifecycle();security();api();headers();std::cout<<"Session capacity, expiry, revocation, per-session quota, clock regression and entropy failure tests passed.\n10000 malformed and 64 altered bearer tests, TLS/origin/CSRF and cross-session rejection passed.\nAuthenticated API create/read/select, read-only and revoked session rejection passed.\n";}
