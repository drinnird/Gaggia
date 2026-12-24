#include "TemporaryProfileApi.h"
#include <cassert>
#include <iostream>
#include <string>
using namespace gaggia::target;
constexpr PhaseLimits limits{12,12,100,200,180000,85,98};
constexpr VerifiedAccess full{true,true,true,true,true};
constexpr VerifiedAccess read{true,true,false,false,false};
using M=ApiMethod;
int main(){
    ProfileLibrary bank(limits);TemporaryProfileApi api(bank,limits);char buf[NativeProfileJson::MaxBytes]{};std::string result;uint64_t now=0;
    const std::string a=R"({"format":"gaggia-native-v2","name":"Synthetic draft","stop":[10000,-1,-1],"phases":[{"predictive":[false,false,false,false,0,0,0],"target":[-1,2,4,4,0],"stop":[5000,-1,-1,-1,-1,-1,-1]}],"temperature_c":93,"phase_temperatures_c":[92]})";
    auto call=[&](M m,std::string_view path,std::string_view body={},VerifiedAccess access=full,size_t cap=sizeof buf,std::string_view type="application/json",bool tick=true){if(tick)now+=1000000;auto r=api.handle({m,path,type,body},access,now,buf,cap);assert(r.length<=cap);result.assign(buf,r.length);return r.status;};
    assert(call(M::Get,"/api/v1/draft",{},read)==200&&result=="{\"revision\":0,\"present\":false,\"persistent\":false}");
    for(unsigned mask=0;mask<31;++mask){VerifiedAccess access{bool(mask&1),bool(mask&2),bool(mask&4),bool(mask&8),bool(mask&16)};assert(call(M::Put,"/api/v1/draft/0",a,access)==((mask&1)?403:401));}
    assert(call(M::Get,"/api/v1/draft/0")==404);
    for(auto p:{"/api/v1/draft/00","/api/v1/draft/4294967296","/api/v1/draft/1/2","/api/v1/draft-save/0/0/1","/api/v1/draft-save//0","/api/v1/draft/1?x"})assert(call(M::Put,p,a)==404);
    assert(call(M::Put,"/api/v1/draft/0",a,full,255)==507);
    assert(call(M::Put,"/api/v1/draft/0",a,full,sizeof buf,"text/plain")==415);
    assert(call(M::Put,"/api/v1/draft/0",a)==200&&bank.count()==0);
    assert(call(M::Put,"/api/v1/draft/1",a,full,sizeof buf,"application/json",false)==429);
    assert(call(M::Get,"/api/v1/draft/0")==409);
    assert(call(M::Get,"/api/v1/draft/1",{},read)==200&&result==a);
    assert(call(M::Get,"/api/v1/draft/1",{},read,10)==507);
    assert(call(M::Put,"/api/v1/draft/1","{}") ==400);
    assert(call(M::Post,"/api/v1/draft-save/1/9")==409&&bank.count()==0);
    assert(call(M::Post,"/api/v1/draft-save/1/0")==201&&bank.count()==1&&result=="{\"generation\":1,\"id\":1,\"revision\":1,\"durable\":false}");
    assert(call(M::Post,"/api/v1/draft-save/1/0")==409&&bank.count()==1);
    assert(call(M::Delete,"/api/v1/draft/0")==409);
    assert(call(M::Delete,"/api/v1/draft/1")==200&&bank.count()==1);
    assert(call(M::Get,"/api/v1/draft/2")==404);
    TemporaryProfileApi reboot(bank,limits);auto r=reboot.handle({M::Get,"/api/v1/draft",{},{}},read,0,buf,sizeof buf);assert(r.status==200&&std::string(buf,r.length)=="{\"revision\":0,\"present\":false,\"persistent\":false}");
    std::cout<<"PASS: isolated RAM draft routes, 31 denied access masks, malformed path rejection, write throttle, revision conflicts, canonical temperature roundtrip, explicit non-durable copy, discard and simulated reboot; no selection or flash. Host service bytes "<<sizeof(TemporaryProfileApi)<<".\n";
}
