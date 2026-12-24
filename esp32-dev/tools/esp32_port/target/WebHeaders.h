#pragma once
#include "WebSession.h"
namespace gaggia::target {
struct WebHeader {std::string_view name{},value{};};
// Adapter for already-framed HTTP requests. Not a wire parser: transport must
// expose each original header occurrence and verify framing, lengths and TLS.
// No cookies, URL parameters, forwarded TLS/origin or user-supplied role flags
// confer authority. The only credential source is the Authorization header.
class WebHeaders {
public:
    static constexpr size_t MaxHeaders=32,MaxHeaderValue=1024,MaxTotal=4096;
    static unsigned extract(bool verifiedTls,const WebHeader* headers,size_t count,WebRequestSecurity& sec,std::string_view& contentType,bool syntheticHttp=false){
        sec={};contentType={};
#if defined(GAGGIA_OPERATIONAL_HTTP) || (defined(GAGGIA_ISOLATED_WEB_USB) && defined(GAGGIA_USB_PASSWORDLESS))
        if(!verifiedTls&&!syntheticHttp)return 403;
#else
        if(!verifiedTls||syntheticHttp)return 403;
#endif
        if(verifiedTls&&syntheticHttp)return 403;
        if(count>MaxHeaders)return 431;
        if(count&&!headers)return 400;
        unsigned seen=0;size_t total=0;WebRequestSecurity parsed{};parsed.verifiedTls=verifiedTls;parsed.syntheticHttp=syntheticHttp;std::string_view type{};
        for(size_t i=0;i<count;++i){auto n=headers[i].name,v=headers[i].value;if(n.empty()||n.size()>64||v.size()>MaxHeaderValue)return 431;
            total+=n.size()+v.size();if(total>MaxTotal)return 431;
            for(char c:n)if(!tokenChar(c))return 400;
            for(unsigned char c:v)if((c<32&&c!='\t')||c==127)return 400;
            while(!v.empty()&&(v.front()==' '||v.front()=='\t'))v.remove_prefix(1);
            while(!v.empty()&&(v.back()==' '||v.back()=='\t'))v.remove_suffix(1);
            unsigned bit=0;if(eq(n,"host")){bit=1;parsed.authority=v;}
            else if(eq(n,"origin")){bit=2;parsed.origin=v;if(v.empty())return 400;}
            else if(eq(n,"authorization")){bit=4;if(v.size()!=71||!eq(v.substr(0,6),"bearer")||v[6]!=' ')return 401;parsed.session=v.substr(7);}
            else if(eq(n,"x-csrf-token")){bit=8;parsed.csrf=v;}
            else if(eq(n,"content-type")){bit=16;type=v;}
            if(bit){if(seen&bit)return 400;seen|=bit;}
        }
        if(!(seen&1)||parsed.authority.empty())return 400;
        if(!(seen&4))return 401;
        sec=parsed;contentType=type;return 0;
    }
private:
    static char lower(char c){return c>='A'&&c<='Z'?char(c-'A'+'a'):c;}
    static bool eq(std::string_view a,std::string_view b){if(a.size()!=b.size())return false;for(size_t i=0;i<a.size();++i)if(lower(a[i])!=b[i])return false;return true;}
    static bool tokenChar(char c){return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||std::string_view("!#$%&'*+-.^_`|~").find(c)!=std::string_view::npos;}
};
class HeaderAuthenticatedProfileApi {
public:
    explicit HeaderAuthenticatedProfileApi(AuthenticatedProfileApi& api):api_(api){}
    ProfileApiReply handle(bool tls,const WebHeader* headers,size_t count,ApiMethod method,std::string_view path,std::string_view body,uint64_t now,char* output,size_t capacity,bool syntheticHttp=false){
        WebRequestSecurity sec{};std::string_view type{};const auto status=WebHeaders::extract(tls,headers,count,sec,type,syntheticHttp);if(status)return {status,0};return api_.handle(sec,{method,path,type,body},now,output,capacity);
    }
private: AuthenticatedProfileApi& api_;
};
}
