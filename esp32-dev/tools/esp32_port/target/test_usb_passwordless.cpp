#define GAGGIA_ISOLATED_WEB_USB 1
#define GAGGIA_USB_PASSWORDLESS 1
#include "WebTestFixtures.h"
#include "WebTransportPump.h"
struct BurstIo {
    std::string input,output;unsigned calls=0;bool readDone=false,wait=false,partial=false;
    const char* retry=nullptr;size_t retrySize=0;
    TransportIo read(char* p,size_t n){++calls;assert(!readDone&&input.size()<=n);readDone=true;std::copy(input.begin(),input.end(),p);return {TransportIoState::Progress,input.size()};}
    TransportIo write(const char* p,size_t n){++calls;if(retry){assert(retry==p&&retrySize==n);retry=nullptr;}if(wait){wait=false;retry=p;retrySize=n;return {TransportIoState::Wait,0};}const size_t count=partial?std::min(n,size_t(7)):n;partial=false;output.append(p,count);return {TransportIoState::Progress,count};}
};
int main(){
    Entropy e;auto policy=sessionPolicy;policy.syntheticHttp=true;WebSessions sessions(policy);OwnerLogin<HostHmac> login(sessions,loginPolicy);
    const PhaseLimits limits{12,12,100,200,180000};ProfileLibrary bank(limits);ProfileSelection sel;ProfileApi api(bank,sel,limits,{100,1000000});AuthenticatedProfileApi auth(sessions,api);HeaderAuthenticatedProfileApi headers(auth);
    WebConnection<HostHmac> c(login,sessions,headers,{1000000,30000000,1000000},Entropy::read,&e);uint64_t now=100;std::string responseHeaders;size_t writes=0;
    auto exchangeRequest=[&](const std::string& request,unsigned status,bool tls=true){++now;assert(c.begin(tls,now));for(size_t i=0;i<request.size();i+=13)c.receive(std::string_view(request).substr(i,13),now);std::string out;writes=0;while(c.state()==ConnectionState::Sending){auto chunk=c.outgoing(now);assert(chunk.size()<=(tls?c.Chunk:c.PlainSendChunk));assert(c.outgoing(now)==chunk);++writes;out+=chunk;assert(c.acknowledge(chunk.size(),now));}assert(out.find("HTTP/1.1 "+std::to_string(status)+" ")==0);responseHeaders=out.substr(0,out.find("\r\n\r\n"));return out.substr(out.find("\r\n\r\n")+4);};
    const auto identity=exchangeRequest(wire("GET","/",""),200);
    assert(identity.find("data-auto-connect=\"true\" hidden")!=std::string::npos&&identity.find("<section id=\"panel\" inert>")!=std::string::npos);
    assert(identity.find("Open test dashboard")==std::string::npos);
    assert(responseHeaders.find("Vary: Accept-Encoding")!=std::string::npos&&responseHeaders.find("Content-Encoding:")==std::string::npos);
    assert(responseHeaders.find(std::string("ETag: ")+DashboardIdentityTag)!=std::string::npos);
    assert(responseHeaders.find("Cache-Control: private, no-cache")!=std::string::npos);
    assert(exchangeRequest(wire("GET","/",std::string("If-None-Match: ")+DashboardIdentityTag+"\r\n"),304).empty());
    assert(responseHeaders.find("Content-Length:")==std::string::npos&&responseHeaders.find("Content-Security-Policy:")!=std::string::npos);
    assert(exchangeRequest(wire("GET","/","If-None-Match: \"old\"\r\n"),200)==identity);

    for(bool tls:{true,false}){
        const auto compressed=exchangeRequest(wire("GET","/","Accept-Encoding: deflate, gzip, br\r\n"),200,tls);
        assert(compressed==std::string(DashboardGzip,sizeof(DashboardGzip)-1));
        assert(responseHeaders.find("Content-Encoding: gzip")!=std::string::npos&&responseHeaders.find("Content-Length: "+std::to_string(compressed.size()))!=std::string::npos);
        assert(compressed.size()<identity.size()/2);
        assert(writes==1+(compressed.size()+(tls?c.Chunk:c.PlainSendChunk)-1)/(tls?c.Chunk:c.PlainSendChunk));
        assert(responseHeaders.find(std::string("ETag: ")+DashboardGzipTag)!=std::string::npos);
        const auto gzipHeader=std::string("Accept-Encoding: gzip\r\nIf-None-Match: ")+DashboardGzipTag+"\r\n";
        assert(exchangeRequest(wire("GET","/",gzipHeader),304,tls).empty()&&writes==1);
        assert(responseHeaders.find("Vary: Accept-Encoding")!=std::string::npos&&responseHeaders.find("Content-Length:")==std::string::npos);
        assert(exchangeRequest(wire("GET","/",std::string("Accept-Encoding: gzip\r\nIf-None-Match: ")+DashboardIdentityTag+"\r\n"),200,tls)==compressed);
        assert(exchangeRequest(wire("GET","/",std::string("If-None-Match: ")+DashboardGzipTag+"\r\n"),200,tls)==identity);
        assert(exchangeRequest(wire("GET","/",gzipHeader+"Origin: https://other.local\r\n"),403,tls).empty());

        assert(exchangeRequest(wire("GET","/","Accept-Encoding: gzip;q=0, br\r\n"),200,tls)==identity);
        assert(responseHeaders.find("Content-Encoding:")==std::string::npos);
    }
    // Bounded USB-only send bursts: one read, stop on backpressure/partial
    // progress, retry exact bytes, and never change the final response.
    for(bool tls:{true,false}){
        BurstIo io;io.input=wire("GET","/","Accept-Encoding: gzip\r\n");
        WebTransportPump<decltype(c),BurstIo,2> pump(c,io);assert(pump.begin(tls,++now));
        assert(pump.step(++now)&&io.calls==1);
        io.wait=true;auto calls=io.calls;assert(pump.step(++now)&&io.calls==calls+1);
        io.partial=true;calls=io.calls;assert(pump.step(++now)&&io.calls==calls+1);
        unsigned burst=0;while(c.state()!=ConnectionState::Closed){calls=io.calls;pump.step(++now);assert(io.calls-calls<=2);if(io.calls-calls==2)++burst;}
        assert(pump.completed()&&burst>0&&io.output.substr(io.output.find("\r\n\r\n")+4)==std::string(DashboardGzip,sizeof(DashboardGzip)-1));
    }
    auto loginHeaders=std::string("Origin: https://gaggia.local\r\nContent-Type: application/octet-stream\r\nContent-Length: 0\r\n");
    exchangeRequest(wire("POST","/api/v1/login","Content-Type: application/octet-stream\r\nContent-Length: 0\r\n"),403);
    exchangeRequest(wire("POST","/api/v1/login","Origin: https://other.local\r\nContent-Type: application/octet-stream\r\nContent-Length: 0\r\n"),403);
    exchangeRequest(wire("POST","/api/v1/login","Origin: https://gaggia.local\r\nContent-Type: application/octet-stream\r\nContent-Length: 1\r\n","x"),403);
    exchangeRequest(wire("GET","/api/v1/catalog",""),401);
    auto response=exchangeRequest(wire("POST","/api/v1/login",loginHeaders),201);assert(response.size()==152);assert(responseHeaders.find("Cache-Control: no-store")!=std::string::npos&&responseHeaders.find("ETag:")==std::string::npos);
    auto token=response.substr(12,64),csrf=response.substr(86,64);assert(exchangeRequest(wire("GET","/api/v1/catalog","Authorization: Bearer "+token+"\r\n"),200)=="{\"generation\":0}");
    exchangeRequest(wire("POST","/api/v1/logout","Authorization: Bearer "+token+"\r\nOrigin: https://gaggia.local\r\n"),403);
    exchangeRequest(wire("POST","/api/v1/logout","Authorization: Bearer "+token+"\r\nOrigin: https://gaggia.local\r\nX-CSRF-Token: "+csrf+"\r\n"),204);
    exchangeRequest(wire("GET","/api/v1/catalog","Authorization: Bearer "+token+"\r\n"),401);
    // Full synthetic HTTP access is independent of TLS session tokens.
    auto httpLogin=std::string("Origin: http://gaggia.local\r\nContent-Type: application/octet-stream\r\nContent-Length: 0\r\n");
    // Verify the actual synthetic network UI contract, not mutable display copy.
    const auto httpDashboard=exchangeRequest(wire("GET","/",""),200,false);
    assert(responseHeaders.find("Location:")==std::string::npos&&httpDashboard.find("id=\"wifiTransportWarning\"")==std::string::npos);
    for(const auto* marker:{"<section id=\"networkPanel\"", "<button id=\"wifiScan\"", "<input id=\"wifiSsid\"", "<input id=\"wifiPassword\" type=\"password\"", "<button id=\"wifiConnect\"", "<button id=\"wifiForget\""})
        assert(httpDashboard.find(marker)!=std::string::npos);
    exchangeRequest(wire("POST","/api/v1/login",loginHeaders),403,false);
    response=exchangeRequest(wire("POST","/api/v1/login",httpLogin),201,false);
    token=response.substr(12,64);csrf=response.substr(86,64);
    auto authHeader="Authorization: Bearer "+token+"\r\n";
    exchangeRequest(wire("GET","/api/v1/catalog",authHeader),200,false);
    exchangeRequest(wire("GET","/api/v1/catalog",authHeader),401,true);
    exchangeRequest(wire("POST","/api/v1/logout",authHeader+"Origin: https://gaggia.local\r\nX-CSRF-Token: "+csrf+"\r\n"),403,false);
    exchangeRequest(wire("POST","/api/v1/logout",authHeader+"Origin: http://gaggia.local\r\nX-CSRF-Token: "+csrf+"\r\n"),204,false);
    c.setCaptivePortal(true);exchangeRequest(wire("GET","/generate_204",""),302,false);
    exchangeRequest(wire("GET","/",""),200,false);
    exchangeRequest(wire("GET","/generate_204",""),401,true);
    assert(HostHmac::calls==0);std::cout<<"USB-only passwordless HTTP and TLS session admission, origin checks, token authorization and revocation passed. Production password path unchanged.\n";
}
