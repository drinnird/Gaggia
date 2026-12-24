#pragma once
// Single service-owner HTTP connection lifecycle AFTER a verified TLS handshake.
// No socket, listener, certificate, RF or actuator code. Transport must close
// the connection when Closed, never pipeline/reuse, and acknowledge only bytes
// accepted by TLS. On WANT_WRITE retry the identical outstanding bytes. Caller
// polls regularly, including when no socket is ready. No blocking I/O here.
#include "HttpRequestFrame.h"
#if defined(GAGGIA_USB_PASSWORDLESS)
#if !defined(GAGGIA_ISOLATED_WEB_USB)
#error Passwordless route is USB synthetic only
#endif
#include "PasswordlessDashboardAsset.h"
#elif defined(GAGGIA_ISOLATED_WEB_USB)
#include "IsolatedDashboardAsset.h"
#else
#include "DashboardAsset.h"
#endif
#include <cstdio>
namespace gaggia::target {
struct ConnectionPolicy {uint64_t receiveUs=0,loginUs=0,sendUs=0;};
enum class ConnectionState:uint8_t {Closed,Receiving,Authenticating,Sending};
inline void eraseWebMemory(char* p,size_t n){volatile char* v=p;while(n--)*v++=0;}
inline const char* httpReason(unsigned status){
    switch(status){case 200:return "OK";case 201:return "Created";case 202:return "Accepted";case 204:return "No Content";case 302:return "Found";case 304:return "Not Modified";case 400:return "Bad Request";case 401:return "Unauthorized";case 403:return "Forbidden";case 404:return "Not Found";case 405:return "Method Not Allowed";case 406:return "Not Acceptable";case 408:return "Request Timeout";case 409:return "Conflict";case 413:return "Content Too Large";case 414:return "URI Too Long";case 415:return "Unsupported Media Type";case 422:return "Unprocessable Content";case 429:return "Too Many Requests";case 431:return "Request Header Fields Too Large";case 500:return "Internal Server Error";case 503:return "Service Unavailable";case 505:return "HTTP Version Not Supported";case 507:return "Insufficient Storage";default:return nullptr;}
}
#if defined(GAGGIA_OPERATIONAL_GZIP)
inline bool acceptsOperationalGzip(const FramedRequest& req){
    auto trim=[](std::string_view v){while(!v.empty()&&(v.front()==' '||v.front()=='\t'))v.remove_prefix(1);while(!v.empty()&&(v.back()==' '||v.back()=='\t'))v.remove_suffix(1);return v;};
    unsigned headers=0;int gzip=-1,wildcard=-1;
    for(size_t i=0;i<req.count;++i){
        if(!HttpRequestFrame::equalName(req.headers[i].name,"accept-encoding"))continue;
        if(++headers>1)return false;
        auto enc=req.headers[i].value;
        while(!enc.empty()){
            const auto comma=enc.find(',');auto item=trim(enc.substr(0,comma));
            const auto semi=item.find(';');const auto name=trim(item.substr(0,semi));
            int* selected=HttpRequestFrame::equalName(name,"gzip")?&gzip:name=="*"?&wildcard:nullptr;
            if(selected){
                if(*selected!=-1)return false;
                bool positive=true;
                if(semi!=std::string_view::npos){
                    auto param=trim(item.substr(semi+1));const auto eq=param.find('=');
                    if(eq==std::string_view::npos||!HttpRequestFrame::equalName(trim(param.substr(0,eq)),"q"))return false;
                    auto q=trim(param.substr(eq+1));
                    if(q.empty()||(q.front()!='0'&&q.front()!='1'))return false;
                    positive=q.front()=='1';const bool one=positive;
                    if(q.size()>1){if(q[1]!='.'||q.size()>5)return false;for(size_t j=2;j<q.size();++j){if(q[j]<'0'||q[j]>'9'||(one&&q[j]!='0'))return false;positive=positive||q[j]!='0';}}
                }
                *selected=positive?1:0;
            }
            if(comma==std::string_view::npos)break;
            enc.remove_prefix(comma+1);
        }
    }
    return !headers||(gzip!=-1?gzip==1:wildcard==1);
}
#endif
template<class Hmac> class WebConnection {
public:
    static constexpr size_t Chunk=1024,PlainSendChunk=4096,ResponseCapacity=9600;
    // Request and response sizes are independent. Dashboard is streamed from
    // immutable flash. Future routes must review worst-case encoded lengths.
    static_assert(ResponseCapacity>=NativeProfileJson::MaxEncodedBytes+256&&
        ResponseCapacity>=CommunityPreviewApi::MaxReplyBytes&&
        ResponseCapacity>=MonitorApi::MaxReplyBytes&&
        ResponseCapacity>=wizard::WizardUiApi::MaxReplyBytes&&
        ResponseCapacity>=ProfileApi::MaxCatalogReplyBytes&&
        ResponseCapacity>=ProfileApi::MutationReplyCapacity,"Review response workspace budget");
    WebConnection(OwnerLogin<Hmac>& login,WebSessions& sessions,HeaderAuthenticatedProfileApi& api,ConnectionPolicy policy,WebEntropy entropy,void* ctx):login_(login),sessions_(sessions),api_(api),policy_(policy),entropy_(entropy),ctx_(ctx){}
    WebConnection(const WebConnection&)=delete;WebConnection& operator=(const WebConnection&)=delete;
    ~WebConnection(){disconnect();}
#if defined(GAGGIA_ISOLATED_WEB_USB) && defined(GAGGIA_USB_PASSWORDLESS)
    using TestRoute=ProfileApiReply(*)(const FramedRequest&,bool,WebSessions&,uint64_t,char*,size_t);
    void setTestRoute(TestRoute route){testRoute_=route;}
    void setCaptivePortal(bool enabled){captive_=enabled;}
#endif
#if defined(GAGGIA_OPERATIONAL_HTTP)
    void setInterfaceOnly(bool locked){if(interfaceOnly_!=locked)sessions_.revokeAll();interfaceOnly_=locked;}
#endif
    bool begin(bool verifiedTls,uint64_t now){
        if(state_!=ConnectionState::Closed||(!verifiedTls&&!sessions_.allowsSyntheticHttp())||!policy_.receiveUs||!policy_.loginUs||!policy_.sendUs||!entropy_||(started_&&now<last_))return false;
        tls_=verifiedTls;started_=true;last_=since_=now;state_=ConnectionState::Receiving;return true;
    }
    ConnectionState state()const{return state_;}
    bool receive(std::string_view bytes,uint64_t now){
        if(!check(now)||state_!=ConnectionState::Receiving)return false;
        if(bytes.size()>Chunk){respond(413,0,now);return false;}
        if(bytes.size()>input_.size()-received_){respond(413,0,now);return false;}
        if(!bytes.empty()){std::copy(bytes.begin(),bytes.end(),input_.begin()+received_);received_+=bytes.size();}
        auto r=frame_.advance(input_.data(),received_);
        if(r.state==FrameState::Rejected){respond(r.status,0,now);return false;}
        if(r.state==FrameState::NeedMore)return true;
        FramedRequest req{};if(!frame_.take(req)){respond(400,0,now);return false;}
        #if defined(GAGGIA_ISOLATED_WEB_USB) && defined(GAGGIA_USB_PASSWORDLESS)
        if(captive_&&!tls_&&req.method==ApiMethod::Get){std::string_view host{};for(size_t i=0;i<req.count;++i)if(HttpRequestFrame::equalName(req.headers[i].name,"host"))host=req.headers[i].value;
            if(!sessions_.allowsDashboard(host,{},true)||req.path=="/generate_204"||req.path=="/gen_204"||req.path=="/hotspot-detect.html"||req.path=="/library/test/success.html"||req.path=="/connecttest.txt"||req.path=="/ncsi.txt"||req.path=="/redirect"){respond(302,0,now);return true;}}
        if(testRoute_){const auto reply=testRoute_(req,tls_,sessions_,now,body_.data(),body_.size());if(reply.status){respond(reply.status,reply.length,now);return true;}}
#endif
        if(req.path=="/"){
            std::string_view host{},origin{};
            for(size_t i=0;i<req.count;++i){const auto& h=req.headers[i];if(HttpRequestFrame::equalName(h.name,"host"))host=h.value;else if(HttpRequestFrame::equalName(h.name,"origin"))origin=h.value;}
            if(req.method!=ApiMethod::Get){respond(405,0,now);return true;}
            if(!sessions_.allowsDashboard(host,origin,!tls_)){respond(403,0,now);return true;}
#if defined(GAGGIA_OPERATIONAL_GZIP)
            if(!acceptsOperationalGzip(req)){respond(406,0,now);return true;}
            respond(200,sizeof(DashboardGzip)-1,now,true,true);return true;
#elif defined(GAGGIA_USB_PASSWORDLESS)
            // Only use gzip when explicitly advertised without parameters.
            // Unknown/weighted encodings conservatively get the identity asset.
            bool gzip=false;unsigned encodingHeaders=0;
            for(size_t i=0;i<req.count;++i)if(HttpRequestFrame::equalName(req.headers[i].name,"accept-encoding")){
                ++encodingHeaders;auto enc=req.headers[i].value;
                while(!enc.empty()){const auto comma=enc.find(',');auto item=enc.substr(0,comma);while(!item.empty()&&(item.front()==' '||item.front()=='\t'))item.remove_prefix(1);while(!item.empty()&&(item.back()==' '||item.back()=='\t'))item.remove_suffix(1);if(HttpRequestFrame::equalName(item,"gzip"))gzip=true;else if(item.size()>4&&HttpRequestFrame::equalName(item.substr(0,4),"gzip")) {gzip=false;break;}if(comma==std::string_view::npos)break;enc.remove_prefix(comma+1);}
            }
            gzip=gzip&&encodingHeaders==1;
            // Revalidate the immutable, unauthenticated shell on every visit.
            // No token or live response is cacheable; never skip host/origin admission.
            const std::string_view tag=gzip?DashboardGzipTag:DashboardIdentityTag;
            unsigned validators=0;bool matches=false;
            for(size_t i=0;i<req.count;++i)if(HttpRequestFrame::equalName(req.headers[i].name,"if-none-match")){++validators;matches=req.headers[i].value==tag;}
            if(validators==1&&matches){respond(304,0,now,true,gzip);return true;}
            if(gzip){respond(200,sizeof(DashboardGzip)-1,now,true,true);return true;}
#endif
#if !defined(GAGGIA_OPERATIONAL_GZIP)
            respond(200,sizeof(DashboardHtml)-1,now,true);return true;
#endif
        }
        if(req.path=="/api/v1/login"){
#if defined(GAGGIA_OPERATIONAL_HTTP)
            if(!tls_&&req.body.empty()){
                std::string_view host{},origin{},type{};unsigned seen=0;
                for(size_t i=0;i<req.count;++i){const auto& h=req.headers[i];unsigned bit=0;if(HttpRequestFrame::equalName(h.name,"host")){host=h.value;bit=1;}else if(HttpRequestFrame::equalName(h.name,"origin")){origin=h.value;bit=2;}else if(HttpRequestFrame::equalName(h.name,"content-type")){type=h.value;bit=4;}if(bit&&(seen&bit)){respond(400,0,now);return true;}seen|=bit;}
                if(req.method!=ApiMethod::Post||type!="application/octet-stream"||origin.empty()||!sessions_.allowsDashboard(host,origin,true)){respond(403,0,now);return true;}
                WebCredentials c{};if(!sessions_.issueAfterAuthentication(now,!interfaceOnly_,entropy_,ctx_,c,true,interfaceOnly_,true)){respond(503,0,now);return true;}
                issued_=c.session;uncommitted_=true;const int n=std::snprintf(body_.data(),body_.size(),"{\"session\":\"%.*s\",\"csrf\":\"%.*s\"}",64,c.session.text.data(),64,c.csrf.text.data());eraseWebMemory(c.session.text.data(),c.session.text.size());eraseWebMemory(c.csrf.text.data(),c.csrf.text.size());if(n<0||size_t(n)>=body_.size()){disconnect();return false;}respond(201,size_t(n),now);return true;
            }
#endif
#if defined(GAGGIA_USB_PASSWORDLESS)
            std::string_view host{},origin{},type{};unsigned seen=0;for(size_t i=0;i<req.count;++i){const auto& h=req.headers[i];unsigned bit=0;if(HttpRequestFrame::equalName(h.name,"host")){host=h.value;bit=1;}else if(HttpRequestFrame::equalName(h.name,"origin")){origin=h.value;bit=2;}else if(HttpRequestFrame::equalName(h.name,"content-type")){type=h.value;bit=4;}if(bit&&(seen&bit)){respond(400,0,now);return true;}seen|=bit;}
            if(req.method!=ApiMethod::Post||!req.body.empty()||type!="application/octet-stream"||origin.empty()||!sessions_.allowsDashboard(host,origin,!tls_)){respond(403,0,now);return true;}
            WebCredentials c{};if(!sessions_.issueAfterAuthentication(now,true,entropy_,ctx_,c,!tls_)){respond(503,0,now);return true;}
            issued_=c.session;uncommitted_=true;const int n=std::snprintf(body_.data(),body_.size(),"{\"session\":\"%.*s\",\"csrf\":\"%.*s\"}",64,c.session.text.data(),64,c.csrf.text.data());eraseWebMemory(c.session.text.data(),c.session.text.size());eraseWebMemory(c.csrf.text.data(),c.csrf.text.size());if(n<0||size_t(n)>=body_.size()){disconnect();return false;}respond(201,size_t(n),now);return true;
#else
            auto result=startFramedLogin(login_,tls_,req,now);clearInput();
            if(result.status==202&&result.ticket){ticket_=result.ticket;state_=ConnectionState::Authenticating;since_=now;return true;}
            respond(result.status,0,now);return true;
#endif
        }
        if(req.path=="/api/v1/logout"){
            WebRequestSecurity sec{};std::string_view type{};
            unsigned status=req.method!=ApiMethod::Post?405:!req.body.empty()?400:WebHeaders::extract(tls_,req.headers.data(),req.count,sec,type,!tls_);
            if(!status)status=sessions_.logout(sec,now);
            respond(status,0,now);return true;
        }
        const auto reply=handleFramedProfile(api_,tls_,req,now,body_.data(),body_.size(),!tls_);respond(reply.status,reply.length,now);return true;
    }
    void poll(uint64_t now){
        if(!check(now)||state_!=ConnectionState::Authenticating)return;
        WebCredentials c{};const auto status=login_.poll(ticket_,now,PasswordJob<Hmac>::MaxSlice,entropy_,ctx_,c);
        if(status==202)return;
        ticket_=0;
        if(status==201){
            issued_=c.session;uncommitted_=true;
            const int n=std::snprintf(body_.data(),body_.size(),"{\"session\":\"%.*s\",\"csrf\":\"%.*s\"}",64,c.session.text.data(),64,c.csrf.text.data());
            eraseWebMemory(c.session.text.data(),c.session.text.size());eraseWebMemory(c.csrf.text.data(),c.csrf.text.size());
            if(n<0||size_t(n)>=body_.size()){disconnect();return;}respond(201,size_t(n),now);
        }else respond(status,0,now);
    }
    std::string_view outgoing(uint64_t now){
        if(!check(now)||state_!=ConnectionState::Sending)return {};
        const bool head=sent_<headLength_;const size_t off=head?sent_:sent_-headLength_;
        const size_t remaining=head?headLength_-off:bodyLength_-off;
        // A larger plaintext write is safe for the isolated test listener;
        // TLS retains its reviewed record size and the request buffer stays 1 KiB.
        const size_t quantum=tls_?Chunk:PlainSendChunk;
        offered_=std::min(remaining,quantum);
#if defined(GAGGIA_OPERATIONAL_GZIP)
        const char* data=dashboard_?DashboardGzip:body_.data();
#else
        const char* data=dashboard_?DashboardHtml:body_.data();
#endif
#if defined(GAGGIA_USB_PASSWORDLESS)
        if(gzip_)data=DashboardGzip;
#endif
        return {head?header_.data()+off:data+off,offered_};
    }
    bool acknowledge(size_t count,uint64_t now){
        if(!check(now)||state_!=ConnectionState::Sending)return false;
        if(count>offered_){disconnect();return false;}
        if(!count)return true;
        sent_+=count;offered_=0;
        if(sent_==headLength_+bodyLength_){uncommitted_=false;disconnect();}
        return true;
    }
    void disconnect(){
        if(ticket_)login_.cancel(ticket_);
        if(uncommitted_)sessions_.revoke(issued_.view());
        eraseWebMemory(issued_.text.data(),issued_.text.size());uncommitted_=false;ticket_=0;dashboard_=false;gzip_=false;
        clearInput();eraseWebMemory(body_.data(),body_.size());header_={};headLength_=bodyLength_=sent_=offered_=0;state_=ConnectionState::Closed;
    }
private:
    bool check(uint64_t now){
        if(state_==ConnectionState::Closed)return false;
        if(now<last_){disconnect();return false;}last_=now;
        const uint64_t limit=state_==ConnectionState::Receiving?policy_.receiveUs:state_==ConnectionState::Authenticating?policy_.loginUs:policy_.sendUs;
        if(now-since_>=limit){if(state_==ConnectionState::Receiving){respond(408,0,now);}else disconnect();return false;}return true;
    }
    void clearInput(){eraseWebMemory(input_.data(),received_);received_=0;frame_=HttpRequestFrame{};}
#if defined(GAGGIA_USB_PASSWORDLESS) || defined(GAGGIA_OPERATIONAL_GZIP)
    static constexpr bool supportsGzip=true;
#else
    static constexpr bool supportsGzip=false;
#endif
    void respond(unsigned status,size_t n,uint64_t now,bool dashboard=false,bool gzip=false){
#if defined(GAGGIA_OPERATIONAL_GZIP)
        const size_t dashboardSize=sizeof(DashboardGzip)-1;
        if(dashboard!=gzip){disconnect();return;}
#else
        size_t dashboardSize=sizeof(DashboardHtml)-1;
#if defined(GAGGIA_USB_PASSWORDLESS)
        if(gzip)dashboardSize=sizeof(DashboardGzip)-1;
#else
        if(gzip){disconnect();return;}
#endif
#endif
        clearInput();const char* reason=httpReason(status);if(!reason||(!dashboard&&n>body_.size())||(status==204&&n)||(gzip&&!dashboard)||(dashboard&&!((status==200&&n==dashboardSize)||(supportsGzip&&status==304&&n==0)))){disconnect();return;}
        char content[96]{};if(status!=204&&status!=304){const int k=std::snprintf(content,sizeof(content),"Content-Length: %u\r\nContent-Type: %s\r\n",unsigned(n),dashboard?"text/html; charset=utf-8":"application/json");if(k<0||size_t(k)>=sizeof(content)){disconnect();return;}}
        char cache[128]="Cache-Control: no-store\r\n";
#if defined(GAGGIA_USB_PASSWORDLESS)
        if(dashboard){const int k=std::snprintf(cache,sizeof(cache),"Cache-Control: private, no-cache\r\nETag: %s\r\n",gzip?DashboardGzipTag:DashboardIdentityTag);if(k<0||size_t(k)>=sizeof(cache)){disconnect();return;}}
#endif
        const int length=std::snprintf(header_.data(),header_.size(),"HTTP/1.1 %u %s\r\n%s%s%sX-Content-Type-Options: nosniff\r\nReferrer-Policy: no-referrer\r\nContent-Security-Policy: %s\r\n%sConnection: close\r\n\r\n",status,reason,content,gzip&&status!=304?"Content-Encoding: gzip\r\nVary: Accept-Encoding\r\n":((dashboard&&supportsGzip)||status==406?"Vary: Accept-Encoding\r\n":""),cache,dashboard?DashboardCsp:"default-src 'none'; frame-ancestors 'none'",status==401?"WWW-Authenticate: Bearer\r\n":status==302?"Location: http://192.168.4.1/\r\n":"");
        if(length<0||size_t(length)>=header_.size()){disconnect();return;}
        dashboard_=dashboard;gzip_=gzip;headLength_=size_t(length);bodyLength_=n;sent_=offered_=0;since_=now;state_=ConnectionState::Sending;
    }
    OwnerLogin<Hmac>& login_;WebSessions& sessions_;HeaderAuthenticatedProfileApi& api_;const ConnectionPolicy policy_;WebEntropy entropy_;void* ctx_;
    std::array<char,HttpRequestFrame::MaxWire> input_{};std::array<char,ResponseCapacity> body_{};std::array<char,640> header_{};
    HttpRequestFrame frame_{};
#if defined(GAGGIA_ISOLATED_WEB_USB) && defined(GAGGIA_USB_PASSWORDLESS)
    TestRoute testRoute_=nullptr;bool captive_=false;
#endif
#if defined(GAGGIA_OPERATIONAL_HTTP)
    bool interfaceOnly_=false;
#endif
    WebToken issued_{};bool tls_=true,uncommitted_=false,started_=false,dashboard_=false,gzip_=false;uint32_t ticket_=0;size_t received_=0,headLength_=0,bodyLength_=0,sent_=0,offered_=0;uint64_t since_=0,last_=0;ConnectionState state_=ConnectionState::Closed;
};
}
