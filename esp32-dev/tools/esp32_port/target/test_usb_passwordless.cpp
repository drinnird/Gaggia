#define GAGGIA_ISOLATED_WEB_USB 1
#define GAGGIA_USB_PASSWORDLESS 1
#include "WebTestFixtures.h"
#include "WebConnection.h"
int main(){
    Entropy e;WebSessions sessions(sessionPolicy);OwnerLogin<HostHmac> login(sessions,loginPolicy);
    const PhaseLimits limits{12,12,100,200,180000};ProfileLibrary bank(limits);ProfileSelection sel;ProfileApi api(bank,sel,limits,{100,1000000});AuthenticatedProfileApi auth(sessions,api);HeaderAuthenticatedProfileApi headers(auth);
    WebConnection<HostHmac> c(login,sessions,headers,{1000000,30000000,1000000},Entropy::read,&e);uint64_t now=100;
    auto exchangeRequest=[&](const std::string& request,unsigned status){++now;assert(c.begin(true,now));for(size_t i=0;i<request.size();i+=13)c.receive(std::string_view(request).substr(i,13),now);std::string out;while(c.state()==ConnectionState::Sending){auto chunk=c.outgoing(now);out+=chunk;assert(c.acknowledge(chunk.size(),now));}assert(out.find("HTTP/1.1 "+std::to_string(status)+" ")==0);return out.substr(out.find("\r\n\r\n")+4);};
    assert(!c.begin(false,now));assert(exchangeRequest(wire("GET","/",""),200).find("Open test dashboard")!=std::string::npos);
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
    assert(HostHmac::calls==0);std::cout<<"USB-only passwordless TLS session admission, origin checks, token authorization and revocation passed. Production password path unchanged.\n";
}
