#include "WebHeaders.h"
#include <cassert>
#include <iostream>
#include <random>
#include <string>
using namespace gaggia::target;
constexpr Gen3ScreenPolicy policy{80000,100000,12000,8000,180000,200000,100000,30000,5000};
static const std::string simple=R"({"name":"Example","waterTemperature":9.3e1,"phases":[{"type":"PRESSURE","target":{"start":0,"end":9.000,"curve":"INSTANT"},"stopConditions":{"time":30000}}]})";
static const std::string rich=R"({"name":"<script>untrusted</script>","waterTemperature":93,"phases":[{"name":"fill","type":"FLOW","target":{"start":0,"end":2,"volume":10,"curve":"LINEAR"},"skip":true,"waterTemperature":91,"stopConditions":{"weight":4}},{"type":"MANUAL"}],"recipe":{"coffeeIn":18,"coffeeOut":36,"ratio":2}})";
struct Entropy {std::mt19937 rng{42};static bool get(void* ptr,uint8_t* out,size_t n){auto& self=*static_cast<Entropy*>(ptr);for(size_t i=0;i<n;++i)out[i]=uint8_t(self.rng());return true;}};
int main(){
    const PhaseLimits limits{12,12,100,200,180000};ProfileLibrary bank(limits);ProfileSelection sel;ProfileApi native(bank,sel,limits,{100,1000000});CommunityPreviewApi preview(policy);
    WebSessions sessions({"gaggia.local","https://gaggia.local",9000000000ULL,9000000000ULL,1000000,20});AuthenticatedProfileApi auth(sessions,native,nullptr,&preview);HeaderAuthenticatedProfileApi headers(auth);Entropy rng;WebCredentials owner{},reader{};assert(sessions.issueAfterAuthentication(1,true,Entropy::get,&rng,owner));assert(sessions.issueAfterAuthentication(1,false,Entropy::get,&rng,reader));
    const std::string bearer="Bearer "+std::string(owner.session.view()),readBearer="Bearer "+std::string(reader.session.view());
    std::array<WebHeader,5> h{{{"Host","gaggia.local"},{"Origin","https://gaggia.local"},{"Authorization",bearer},{"X-CSRF-Token",owner.csrf.view()},{"Content-Type","application/json"}}};
    char out[16385]{};uint64_t now=2;auto call=[&](std::string_view bytes,ApiMethod method=ApiMethod::Post,size_t cap=16384){return headers.handle(true,h.data(),h.size(),method,CommunityPreviewApi::Path,bytes,now,out,cap);};
    assert(headers.handle(false,h.data(),h.size(),ApiMethod::Post,CommunityPreviewApi::Path,simple,now,out,sizeof out).status==403);
    auto old=h;h[2].value=readBearer;h[3].value=reader.csrf.view();assert(call(simple).status==403);h=old;h[1].value="https://evil.test";assert(call(simple).status==403);h=old;h[3].value=reader.csrf.view();assert(call(simple).status==403);h=old;h[2].value="";assert(call(simple).status==401);h=old;
    assert(call({},ApiMethod::Get).status==405);h[4].value="text/plain";assert(call(simple).status==415);h=old;
    auto res=call(simple);assert(res.status==200&&res.length==std::strlen(out));std::cout<<out<<'\n';assert(call(simple).status==429);
    now+=1000000;res=call(rich);assert(res.status==200&&std::string(out).find("<script>")==std::string::npos);std::cout<<out<<'\n';
    std::string outside=simple;outside.replace(outside.find("9.000"),5,"99");now+=1000000;assert(call(outside).status==200);std::cout<<out<<'\n';
    std::string max="{\"name\":\"32 phases\",\"waterTemperature\":93,\"phases\":[";const std::string phase=R"({"type":"FLOW","target":{"end":2,"curve":"LINEAR"},"stopConditions":{"time":30000}})";for(unsigned i=0;i<32;++i){if(i)max+=',';max+=phase;}max+="]}";max.resize(16384,' ');now+=1000000;assert(call(max).status==200);std::cout<<out<<'\n';
    now+=1000000;assert(call(std::string(16385,' ')).status==413);assert(call("").status==400);
    // No normalization of duplicate keys or unknown fields. No repository changes.
    std::string duplicate=simple;duplicate.insert(1,"\"name\":\"duplicate\",");assert(call(duplicate).status==400);now+=1000000;std::string unknown=simple;unknown.insert(1,"\"remoteStart\":true,");assert(call(unknown).status==400);
    CommunityPreviewApi direct(policy);VerifiedAccess access{true,true,true,true,true};ProfileApiRequest req{ApiMethod::Post,CommunityPreviewApi::Path,"application/json",simple};now+=1000000;res=direct.handle(req,access,now,out,sizeof out);assert(res.status==200);auto expected=std::string(out,res.length);const auto length=res.length;
    for(size_t cap:{size_t(1),length-1,length,length+1,length+2}){now+=1000000;std::memset(out,0x5a,sizeof out);res=direct.handle(req,access,now,out,cap);if(cap<=length)assert(res.status==507&&!res.length&&!out[0]);else assert(res.status==200&&std::string(out)==expected);assert(out[cap]==0x5a);}
    assert(direct.handle(req,access,now-1,out,sizeof out).status==503);
    CommunityPreviewApi bad({});assert(bad.handle(req,access,now,out,sizeof out).status==503);
    // Each exact prefix is invalid; 1,000 random raw documents rejected without parsing escapes in browser.
    for(size_t i=1;i<simple.size();++i){now+=1000000;req.body=std::string_view(simple.data(),i);assert(direct.handle(req,access,now,out,sizeof out).status==400);}
    std::mt19937 fuzz(77);for(unsigned i=0;i<1000;++i){std::string malformed="!";for(unsigned j=0;j<100;++j)malformed+=char(fuzz());now+=1000000;req.body=malformed;assert(direct.handle(req,access,now,out,sizeof out).status==400);}
    assert(bank.count()==0&&bank.generation()==0);SelectionReceipt receipt{};assert(!sel.take(receipt));sessions.revokeAll();assert(call(simple).status==401);
    std::cout<<"Community preview auth, origin, CSRF, content type, global admission, exact decimal tokens, 32-phase 16KiB boundary, 5 output boundary canaries, "<<simple.size()-1<<" truncated prefixes, 1000 malformed documents and no library/selection mutation passed.\n";
}
