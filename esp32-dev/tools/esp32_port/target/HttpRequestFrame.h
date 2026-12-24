#pragma once
// Strict single-request HTTP/1.1 framing for a future TLS listener. No socket,
// TLS, connection reuse, HTTP/2, proxy, chunked requests or response writer.
// Caller owns an append-only buffer at a stable address until dispatch ends;
// only the authenticated transport owner may assert verified TLS. Close every
// connection after its single response, including failures. Enforce transport
// deadlines and per-client budgets outside this class.
#include "WebHeaders.h"
#include "WebPassword.h"
namespace gaggia::target {
struct FramedRequest {
    ApiMethod method=ApiMethod::Get;std::string_view path{},body{};
    std::array<WebHeader,WebHeaders::MaxHeaders> headers{};size_t count=0;
};
enum class FrameState:uint8_t {NeedMore,Complete,Rejected};
struct FrameResult {FrameState state=FrameState::NeedMore;unsigned status=0;};
class HttpRequestFrame {
public:
    static constexpr size_t MaxHead=4096,MaxBody=NativeProfileJson::MaxBytes,MaxWire=MaxHead+MaxBody;
    FrameResult advance(const char* data,size_t size){
        if(result_.state==FrameState::Rejected)return result_;
        if(!data||size<received_||(base_&&base_!=data))return reject(400);
        if(size>MaxWire)return reject(413);
        base_=data;received_=size;
        if(!headEnd_){
            // Examine each header byte at most once; bounded four-byte suffix.
            while(scan_<size&&scan_<MaxHead){++scan_;if(scan_>=4&&std::string_view(data+scan_-4,4)=="\r\n\r\n"){headEnd_=scan_;break;}}
            if(!headEnd_)return size>=MaxHead?reject(431):result_;
            const unsigned code=parseHead(std::string_view(data,headEnd_));if(code)return reject(code);
        }
        const size_t expected=headEnd_+bodyLength_;
        if(size>expected)return reject(400); // no trailing bytes / pipelining
        if(size<expected)return result_;
        request_.body=std::string_view(data+headEnd_,bodyLength_);result_={FrameState::Complete,0};return result_;
    }
    bool take(FramedRequest& out){out={};if(taken_||result_.state!=FrameState::Complete)return false;taken_=true;out=request_;return true;}
    static bool equalName(std::string_view a,std::string_view b){if(a.size()!=b.size())return false;for(size_t i=0;i<a.size();++i){char c=a[i];if(c>='A'&&c<='Z')c=char(c-'A'+'a');if(c!=b[i])return false;}return true;}
private:
    static bool token(char c){return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||std::string_view("!#$%&'*+-.^_`|~").find(c)!=std::string_view::npos;}
    static std::string_view trim(std::string_view v){while(!v.empty()&&(v.front()==' '||v.front()=='\t'))v.remove_prefix(1);while(!v.empty()&&(v.back()==' '||v.back()=='\t'))v.remove_suffix(1);return v;}
    FrameResult reject(unsigned code){request_={};result_={FrameState::Rejected,code};return result_;}
    unsigned parseHead(std::string_view head){
        auto pos=head.find("\r\n");if(pos==std::string_view::npos)return 400;auto line=head.substr(0,pos);head.remove_prefix(pos+2);
        const auto first=line.find(' ');if(first==std::string_view::npos)return 400;const auto second=line.find(' ',first+1);if(second==std::string_view::npos)return 400;
        const auto method=line.substr(0,first),path=line.substr(first+1,second-first-1),version=line.substr(second+1);
        if(version!="HTTP/1.1")return version.substr(0,5)=="HTTP/"?505:400;
        if(method=="GET")request_.method=ApiMethod::Get;else if(method=="POST")request_.method=ApiMethod::Post;else if(method=="PUT")request_.method=ApiMethod::Put;else if(method=="DELETE")request_.method=ApiMethod::Delete;else return 405;
        if(path.size()>ProfileApi::MaxPath)return 414;
        if(path.empty()||path.front()!='/'||(path.size()>1&&path[1]=='/'))return 400;
        for(unsigned char c:path)if(c<=32||c>=127||c=='%'||c=='?'||c=='#'||c=='\\')return 400;
        request_.path=path;unsigned seen=0;
        while(true){pos=head.find("\r\n");if(pos==std::string_view::npos)return 400;line=head.substr(0,pos);head.remove_prefix(pos+2);if(line.empty()){if(!head.empty())return 400;break;}
            if(request_.count==request_.headers.size())return 431;
            const auto colon=line.find(':');if(colon==std::string_view::npos||!colon||colon>64)return 400;
            auto name=line.substr(0,colon),value=line.substr(colon+1);if(value.size()>WebHeaders::MaxHeaderValue)return 431;
            for(char c:name)if(!token(c))return 400;
            for(unsigned char c:value)if((c<32&&c!='\t')||c==127)return 400;
            value=trim(value);unsigned bit=0;
            if(equalName(name,"host")){bit=1;if(value.empty())return 400;}
            else if(equalName(name,"origin")){bit=2;if(value.empty())return 400;}
            else if(equalName(name,"authorization"))bit=4;
            else if(equalName(name,"x-csrf-token"))bit=8;
            else if(equalName(name,"content-type"))bit=16;
            else if(equalName(name,"content-length")){
                bit=32;if(value.empty())return 400;size_t length=0;for(char c:value){if(c<'0'||c>'9')return 400;const auto digit=unsigned(c-'0');if(length>(MaxBody-digit)/10)return 413;length=length*10+digit;}bodyLength_=length;
            }else if(equalName(name,"transfer-encoding")||equalName(name,"expect")||equalName(name,"upgrade")||equalName(name,"trailer")||equalName(name,"proxy-connection"))return 400;
            else if(equalName(name,"content-encoding")){bit=64;if(value!="identity")return 415;}
            if(bit){if(seen&bit)return 400;seen|=bit;}
            request_.headers[request_.count++]={name,value};
        }
        if(!(seen&1)||(request_.method==ApiMethod::Get&&bodyLength_))return 400;
        return 0;
    }
    const char* base_=nullptr;size_t received_=0,scan_=0,headEnd_=0,bodyLength_=0;bool taken_=false;FrameResult result_{};FramedRequest request_{};
};
inline ProfileApiReply handleFramedProfile(HeaderAuthenticatedProfileApi& api,bool tls,const FramedRequest& req,uint64_t now,char* output,size_t capacity,bool syntheticHttp=false){
    if(req.count>req.headers.size())return {431,0};
    return api.handle(tls,req.headers.data(),req.count,req.method,req.path,req.body,now,output,capacity,syntheticHttp);
}
template<class Hmac> LoginStart startFramedLogin(OwnerLogin<Hmac>& gate,bool tls,const FramedRequest& req,uint64_t now){
#if !defined(GAGGIA_OPERATIONAL_HTTP)
    if(!tls)return {403,0};
#endif
    if(req.path!="/api/v1/login")return {404,0};
    if(req.method!=ApiMethod::Post)return {405,0};
    if(req.count>req.headers.size())return {431,0};
    std::string_view host{},origin{},type{};unsigned seen=0;
    for(size_t i=0;i<req.count;++i){const auto& h=req.headers[i];unsigned bit=0;if(HttpRequestFrame::equalName(h.name,"host")){bit=1;host=h.value;}else if(HttpRequestFrame::equalName(h.name,"origin")){bit=2;origin=h.value;}else if(HttpRequestFrame::equalName(h.name,"content-type")){bit=4;type=h.value;}if(bit){if(seen&bit)return {400,0};seen|=bit;}}
    if(!(seen&1)||!(seen&2))return {403,0};
    if(type!="application/octet-stream")return {415,0};
    if(req.body.empty()||req.body.size()>PasswordJob<Hmac>::MaxPasswordBytes)return {400,0};
    // Password bytes are read only after framing; the transport must wipe its
    // request buffer after begin and never log the body. Do not return ticket
    // to browser: the connection owner polls and emits credentials once.
    return gate.start(tls,host,origin,req.body,now);
}
}
