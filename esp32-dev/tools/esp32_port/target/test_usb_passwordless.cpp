#define GAGGIA_ISOLATED_WEB_USB 1
#define GAGGIA_USB_PASSWORDLESS 1
#include "WebTestFixtures.h"
#include "WebConnection.h"
int main(){
    Entropy e;auto policy=sessionPolicy;policy.syntheticHttp=true;WebSessions sessions(policy);OwnerLogin<HostHmac> login(sessions,loginPolicy);
    const PhaseLimits limits{12,12,100,200,180000};ProfileLibrary bank(limits);ProfileSelection sel;ProfileApi api(bank,sel,limits,{100,1000000});AuthenticatedProfileApi auth(sessions,api);HeaderAuthenticatedProfileApi headers(auth);
    WebConnection<HostHmac> c(login,sessions,headers,{1000000,30000000,1000000},Entropy::read,&e);uint64_t now=100;std::string responseHeaders;
    auto exchangeRequest=[&](const std::string& request,unsigned status,bool tls=true){++now;assert(c.begin(tls,now));for(size_t i=0;i<request.size();i+=13)c.receive(std::string_view(request).substr(i,13),now);std::string out;while(c.state()==ConnectionState::Sending){auto chunk=c.outgoing(now);out+=chunk;assert(c.acknowledge(chunk.size(),now));}assert(out.find("HTTP/1.1 "+std::to_string(status)+" ")==0);responseHeaders=out.substr(0,out.find("\r\n\r\n"));return out.substr(out.find("\r\n\r\n")+4);};
    const auto identity=exchangeRequest(wire("GET","/",""),200);
    assert(identity.find("data-auto-connect=\"true\" hidden")!=std::string::npos&&identity.find("<section id=\"panel\" inert>")!=std::string::npos);
    assert(identity.find("Open test dashboard")==std::string::npos);
    assert(responseHeaders.find("Vary: Accept-Encoding")!=std::string::npos&&responseHeaders.find("Content-Encoding:")==std::string::npos);
    for(bool tls:{true,false}){
        const auto compressed=exchangeRequest(wire("GET","/","Accept-Encoding: deflate, gzip, br\r\n"),200,tls);
        assert(compressed==std::string(DashboardGzip,sizeof(DashboardGzip)-1));
        assert(responseHeaders.find("Content-Encoding: gzip")!=std::string::npos&&responseHeaders.find("Content-Length: "+std::to_string(compressed.size()))!=std::string::npos);
        assert(compressed.size()<identity.size()/2);
        assert(exchangeRequest(wire("GET","/","Accept-Encoding: gzip;q=0, br\r\n"),200,tls)==identity);
        assert(responseHeaders.find("Content-Encoding:")==std::string::npos);
    }
    auto loginHeaders=std::string("Origin: https://gaggia.local\r\nContent-Type: application/octet-stream\r\nContent-Length: 0\r\n");
    exchangeRequest(wire("POST","/api/v1/login","Content-Type: application/octet-stream\r\nContent-Length: 0\r\n"),403);
    exchangeRequest(wire("POST","/api/v1/login","Origin: https://other.local\r\nContent-Type: application/octet-stream\r\nContent-Length: 0\r\n"),403);
    exchangeRequest(wire("POST","/api/v1/login","Origin: https://gaggia.local\r\nContent-Type: application/octet-stream\r\nContent-Length: 1\r\n","x"),403);
    exchangeRequest(wire("GET","/api/v1/catalog",""),401);
    auto response=exchangeRequest(wire("POST","/api/v1/login",loginHeaders),201);assert(response.size()==152);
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
