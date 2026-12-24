#include "BenchHttp.h"
#include <cassert>
#include <iostream>
#include <string>
#include <random>
using namespace gaggia::bench::net;
int main(){
    const std::string header="Host: 192.168.4.1\r\nUser-Agent: Test\r\nSec-Fetch-Site: same-origin\r\n\r\n";
    unsigned fragments=0;
    for(const auto route:{Route::Page,Route::Script,Route::Status,Route::Missing}){
        const char* path=route==Route::Page?"/":route==Route::Script?"/bench.js":route==Route::Status?"/api/v1/bench":"/api/v1/settings";
        const auto request=std::string("GET ")+path+" HTTP/1.1\r\n"+header;
        for(size_t i=0;i<request.size();++i){assert(parse(std::string_view(request).substr(0,i))==Route::Pending);++fragments;}
        assert(parse(request)==route);
    }
    const std::string valid="GET /api/v1/bench HTTP/1.1\r\n";
    for(const auto& h:{"Host: other.example\r\n\r\n","\r\n","Host: 192.168.4.1\r\nHost: 192.168.4.1\r\n\r\n","Host: 192.168.4.1\r\nContent-Length: 1\r\n\r\n","Host: 192.168.4.1\r\nTransfer-Encoding: chunked\r\n\r\n","Host: 192.168.4.1\r\nOrigin: https://other.example\r\n\r\n","Host: 192.168.4.1\r\nSec-Fetch-Site: cross-site\r\n\r\n","Host: 192.168.4.1\r\nUpgrade: websocket\r\n\r\n","Host: 192.168.4.1\r\n folded\r\n\r\n","Host: 192.168.4.1\r\n\r\nbody","Host: 192.168.4.1\r\n\r\nGET / HTTP/1.1\r\n\r\n"})assert(parse(valid+h)==Route::Reject);
    for(const char* method:{"POST","PUT","DELETE","PATCH","HEAD","OPTIONS"})assert(parse(std::string(method)+" /api/v1/bench HTTP/1.1\r\n"+header)==Route::Reject);
    for(const char* path:{"/api/v1/calibration","/api/v1/profile","/api/v1/select","/api/v1/telemetry","/api/v1/bench?x=1","/api/v1/%62ench","//evil.example/","/api/v1/bench/"})assert(parse(std::string("GET ")+path+" HTTP/1.1\r\n"+header)==Route::Missing);
    assert(parse(valid+"HOST: 192.168.4.1:443\r\nContent-Length: 0\r\nOrigin: https://192.168.4.1\r\n\r\n")==Route::Status);
    assert(parse(valid+"Host: 192.168.4.1:80\r\nOrigin: http://192.168.4.1\r\n\r\n",false)==Route::Status);
    assert(parse(valid+"Host: 192.168.4.1:80\r\n\r\n")==Route::Reject);
    assert(parse(valid+"Host: 192.168.4.1:443\r\n\r\n",false)==Route::Reject);
    assert(parse(valid+"Host: 192.168.4.1\r\nOrigin: https://192.168.4.1\r\n\r\n",false)==Route::Reject);
    assert(parse(std::string(requestCap,'x'))==Route::Reject);assert(parse(std::string(requestCap+1,'x'))==Route::Reject);
    std::string prefix=valid+"Host: 192.168.4.1\r\nX-Long: ";assert(parse(prefix+std::string(requestCap-prefix.size()-4,'a')+"\r\n\r\n")==Route::Status);assert(parse(prefix+std::string(requestCap-prefix.size()-3,'a')+"\r\n\r\n")==Route::Reject);
    std::mt19937 rng(55);for(unsigned i=0;i<10000;++i){std::string s(rng()%4097,'\0');for(char& c:s)c=char(rng()%256);auto r=parse(s);assert(r==Route::Reject||r==Route::Pending);}
    // Content and header lengths must fit actual fixed response storage.
    assert(sizeof page<3500&&sizeof script<3500);assert(std::string_view(page).find("WP60")!=std::string_view::npos);
    std::cout<<fragments<<" fragmented HTTP prefixes; 31 malformed/authority/route cases; exact capacity; 10000 randomized bytestrings passed.\n";
}
