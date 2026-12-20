#include "WifiProvisioningGate.h"
#include <cassert>
#include <iostream>
#include <string>
using namespace gaggia::lcd_preview;
int main(){
    WifiProvisioningGate gate; unsigned sent=0,cancelled=0;uint64_t last=0;
    auto submit=[&](uint64_t id,WifiAction,std::string_view,std::string_view){++sent;last=id;return true;};
    auto cancel=[&](uint64_t id){assert(id==last);++cancelled;};
    assert(!gate.begin(WifiAction::Join,false,0,"Test","testpass",submit));
    assert(!gate.begin(WifiAction::Join,true,0,"Test","short",submit));
    assert(!gate.begin(WifiAction::Join,true,0,std::string(33,'a'),"testpass",submit));
    assert(!gate.begin(WifiAction::Scan,true,0,"Test","",submit));
    assert(!gate.begin(WifiAction::Scan,true,UINT64_MAX,"","",submit));
    assert(sent==0);
    assert(gate.begin(WifiAction::Scan,true,1,"","",submit));auto scan=last;
    assert(!gate.begin(WifiAction::Forget,true,2,"","",submit));
    assert(!gate.complete(scan+1,true)); assert(gate.cancelScan(cancel)); assert(gate.busy());
    assert(!gate.begin(WifiAction::Join,true,3,"Test","testpass",submit));
    assert(gate.complete(scan,true)&&gate.state()==WifiState::Failed);
    assert(gate.begin(WifiAction::Join,true,10,"Test","testpass",submit));auto join=last;
    assert(!gate.cancelScan(cancel)); assert(!gate.complete(scan,true));
    gate.tick(30009,cancel);assert(gate.state()==WifiState::Busy);
    gate.tick(30010,cancel);assert(gate.state()==WifiState::Draining);
    gate.tick(40000,cancel);assert(cancelled==2);
    assert(!gate.begin(WifiAction::Scan,true,40000,"","",submit));
    assert(gate.complete(join,true)&&gate.state()==WifiState::Failed);
    assert(gate.begin(WifiAction::Join,true,40001,"Test","testpass",submit));
    assert(gate.complete(last,true)&&gate.state()==WifiState::Succeeded);
    assert(gate.begin(WifiAction::Forget,true,40002,"","",submit));gate.tick(40001,cancel);
    assert(gate.state()==WifiState::Draining);assert(gate.complete(last,false));
    auto reject=[](uint64_t,WifiAction,std::string_view,std::string_view){return false;};
    assert(!gate.begin(WifiAction::Scan,true,50000,"","",reject));assert(gate.state()==WifiState::Failed);
    for(unsigned a=0;a<256;++a){std::string ssid(1,char(a)),pass(8,char(a));assert(validWifiCredentials(ssid,"testpass")== (a>=32&&a!=127));assert(validWifiCredentials("Test",pass)==(a>=32&&a<=126));}
    for(unsigned n=0;n<70;++n){assert(validWifiCredentials(std::string(n,'a'),"testpass")== (n>0&&n<=32));assert(validWifiCredentials("Test",std::string(n,'a'))==(n>=8&&n<=63));}
    std::cout<<"Wi-Fi provisioning gate: credential bounds/bytes, idle gate, queue rejection, duplicate/stale completion, cancellation, timeout/drain, clock rollback passed (host only).\n";
}
