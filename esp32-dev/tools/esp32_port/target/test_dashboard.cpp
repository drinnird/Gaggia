#include "WebTestFixtures.h"
#include "WebConnection.h"
using Conn=WebConnection<HostHmac>;
static std::string drain(Conn& c,uint64_t now,size_t chunk){std::string out;while(c.state()==ConnectionState::Sending){auto part=c.outgoing(now);assert(!part.empty()&&part.size()<=Conn::Chunk);auto retry=c.outgoing(now);assert(retry.data()==part.data()&&retry.size()==part.size());size_t n=std::min(chunk,part.size());out.append(part.data(),n);assert(c.acknowledge(0,now)&&c.acknowledge(n,now));}assert(c.state()==ConnectionState::Closed);return out;}
int main(){
    Entropy e;WebSessions sessions(sessionPolicy);OwnerLogin<HostHmac> login(sessions,loginPolicy);const PhaseLimits limits{12,12,100,200,180000};ProfileLibrary bank(limits);ProfileSelection sel;ProfileApi api(bank,sel,limits,{100,1000000});AuthenticatedProfileApi auth(sessions,api);HeaderAuthenticatedProfileApi headers(auth);Conn c(login,sessions,headers,{1000000,30000000,1000000},Entropy::read,&e);
#if defined(GAGGIA_OPERATIONAL_GZIP)
    const auto get=wire("GET","/","Accept-Encoding: gzip, deflate, br\r\n");
    const std::string expected(DashboardGzip,sizeof(DashboardGzip)-1);
#else
    const auto get=wire("GET","/","");
    const std::string expected(DashboardHtml,sizeof(DashboardHtml)-1);
#endif
    uint64_t now=0;
    for(size_t split=0;split<=get.size();++split){assert(c.begin(true,++now));assert(c.receive(std::string_view(get).substr(0,split),now));if(split<get.size())assert(c.receive(std::string_view(get).substr(split),now));auto r=drain(c,now,1+split%101);auto at=r.find("\r\n\r\n");assert(at!=std::string::npos&&r.find("HTTP/1.1 200 OK\r\n")==0);assert(r.find("Content-Type: text/html; charset=utf-8\r\n")!=std::string::npos);assert(r.find(std::string("Content-Security-Policy: ")+DashboardCsp+"\r\n")!=std::string::npos);assert(r.find("Content-Length: "+std::to_string(expected.size())+"\r\n")!=std::string::npos);assert(r.substr(at+4)==expected);assert(r.find("Cache-Control: no-store\r\n")!=std::string::npos);
#if defined(GAGGIA_OPERATIONAL_GZIP)
    assert(r.find("Content-Encoding: gzip\r\n")!=std::string::npos&&r.find("Vary: Accept-Encoding\r\n")!=std::string::npos);
#else
    assert(r.find("Content-Encoding:")==std::string::npos);
#endif
    }
    auto check=[&](std::string request,unsigned status){assert(c.begin(true,++now));c.receive(request,now);auto r=drain(c,now,1024);assert(r.find("HTTP/1.1 "+std::to_string(status)+" ")==0);assert(r.find("Content-Type: application/json\r\n")!=std::string::npos);assert(r.find("Machine monitor")==std::string::npos);};
#if defined(GAGGIA_OPERATIONAL_GZIP)
    assert(expected.size()<100000&&static_cast<unsigned char>(expected[0])==0x1f&&static_cast<unsigned char>(expected[1])==0x8b);
    for(const std::string enc:{"", "Accept-Encoding: GZIP;q=0.5, br\r\n", "Accept-Encoding: *;q=1\r\n", "Accept-Encoding: gzip;q=1.000\r\n"}){
        assert(c.begin(true,++now));assert(c.receive(wire("GET","/",enc),now));auto r=drain(c,now,97);assert(r.find("HTTP/1.1 200 OK\r\n")==0&&r.substr(r.find("\r\n\r\n")+4)==expected);
    }
    for(const std::string enc:{"Accept-Encoding: identity\r\n", "Accept-Encoding: gzip;q=0, *;q=1\r\n", "Accept-Encoding: gzip;q=0.000\r\n", "Accept-Encoding: gzip;q=1.01\r\n", "Accept-Encoding: gzip, gzip;q=0\r\n", "Accept-Encoding: gzip\r\nAccept-Encoding: gzip\r\n"})check(wire("GET","/",enc),406);
    assert(!c.begin(false,++now));
#endif
    check("GET / HTTP/1.1\r\nHost: other.local\r\n\r\n",403);check(wire("GET","/","Origin: https://other.local\r\n"),403);check(wire("POST","/",""),405);check(wire("GET","/api/v1/telemetry",""),401);check(wire("GET","/other",""),401);
    assert(c.begin(true,++now));assert(c.receive(get,now));auto p=c.outgoing(now);assert(!p.empty());assert(c.acknowledge(1,now));c.disconnect();check(wire("GET","/api/v1/catalog",""),401);assert(bank.count()==0);
    std::cout<<get.size()+1<<" fragmented dashboard responses; CSP, content length, host/origin checks, immutable flash asset, partial writes, cancellation and unauthenticated API denial verified.\n";
}
