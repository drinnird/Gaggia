#include "SensorDiagnostics.h"
#include <cassert>
#include <cstring>
#include <iostream>
using namespace gaggia::target;
int main(){
    constexpr auto pressure=RawSensorKind::Pressure1015,temperature=RawSensorKind::Temperature31855;
    const gaggia::control::Sample p{gaggia::control::pressure1015(166u<<4,true).value,100000,true};
    const gaggia::control::Sample t{92,100000,true};
    SensorDiagnostic a{{1,p},{pressure,166u<<4,p}},b{{2,t},{temperature,368u<<18,t}};
    ProfileApiRequest r{ApiMethod::Get,"/api/v1/calibration/sensors",{}, {}};VerifiedAccess ok{true,true,false,false,false};char out[512]{};
    assert(sensorDiagnosticsReply(r,ok,110000,a,b,out,sizeof out).status==200);
    assert(std::strstr(out,"\"code\":166")&&std::strstr(out,"\"value\":92"));
    assert(sensorDiagnosticsReply(r,{},110000,a,b,out,sizeof out).status==401);
    assert(sensorDiagnosticsReply(r,{true,false},110000,a,b,out,sizeof out).status==403);
    for(auto m:{ApiMethod::Post,ApiMethod::Put,ApiMethod::Delete}){r.method=m;assert(sensorDiagnosticsReply(r,ok,110000,a,b,out,sizeof out).status==405);}r.method=ApiMethod::Get;
    r.body="x";assert(sensorDiagnosticsReply(r,ok,110000,a,b,out,sizeof out).status==400);r.body={};
    assert(sensorDiagnosticsReply(r,ok,110000,a,b,out,8).status==507&&out[0]==0);
    assert(sensorDiagnosticsReply(r,ok,300000,a,b,out,sizeof out).status==200);assert(std::strstr(out,"\"pressure\":null,\"temperature\":null"));
    for(unsigned mask=0;mask<256;++mask){auto d=a;if(mask&1)d.publication.sequence=0;if(mask&2)d.publication.sample.valid=false;if(mask&4)d.receipt.sample.valid=false;if(mask&8)d.receipt.sample.time++;if(mask&16)d.receipt.word|=1;if(mask&32)d.receipt.kind=temperature;if(mask&64)d.receipt.sample.value=1;if(mask&128)d.publication.sample.failure=gaggia::control::SampleFailure::Transport;assert(diagnosticUsable(d,pressure,110000,30000)==(mask==0));}
    assert(!diagnosticUsable(a,pressure,99999,30000));
    assert(!diagnosticUsable(a,pressure,130001,30000));
    assert(diagnosticUsable(a,pressure,130000,30000));
    std::cout<<"PASS: sensor diagnostic endpoint access, method, capacity, freshness and 256 integrity combinations\n";
}
