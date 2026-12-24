#include "StationRejoin.h"
#include "WifiKeyboard.h"
#include "FactoryProfiles.h"
#include <cassert>
#include <iostream>
#include <string>
using namespace gaggia::target;
struct Radio {
    bool enabled=false,prepareOk=true,match=true,discoveryOnly=false;StationLink current{};std::string name,pass;
    bool prepared()const{return enabled;}
    bool discovery()const{return enabled&&discoveryOnly;}
    bool prepareDiscovery(){if(enabled)return false;enabled=discoveryOnly=true;return true;}
    bool prepare(std::string_view n,std::string_view p){if(enabled||!prepareOk)return false;enabled=true;name=n;pass=p;return true;}
    bool credentials(StationCredentials& c)const{return enabled&&c.set(name,pass);}
    bool matches(std::string_view s)const{return enabled&&match&&current.ready()&&s==name;}
    bool beginAttempt(){current={0,current.epoch+1};return true;}
    void cancelAttempt(){current={0,current.epoch+1};}
    StationLink link()const{return current;}
    void shutdown(){cancelAttempt();enabled=discoveryOnly=false;name.clear();pass.clear();}
};
struct Service {bool running=false;unsigned stops=0;bool start(uint64_t){running=true;return true;}bool step(uint64_t){return running;}void stop(){running=false;++stops;}};
int main(){
    Radio r;Service s;StationOwner<Radio,Service> owner(r,s,{20000000,1000000,60000000,2000000});StationRejoin<Radio,decltype(owner)> join(r,owner);
    assert(r.prepare("old","oldpassword")&&owner.start(1));r.current.ipv4=1;assert(owner.step(2,true,true)&&owner.step(3,true,true)&&s.running);
    assert(!join.begin(4,false,"new","newpassword"));assert(!join.begin(4,true,"new","short"));assert(s.running);
    assert(join.begin(4,true,"new","newpassword")&&join.busy()&&!s.running&&r.name=="new");assert(!join.begin(5,true,"other","password"));
    r.current.ipv4=2;r.match=false;join.poll(100,true,true);join.poll(500000,true,true);assert(join.busy());
    r.match=true;join.poll(500001,true,true);++r.current.epoch;join.poll(800000,true,true);join.poll(1049999,true,true);assert(join.busy());join.poll(1050000,true,true);assert(join.state()==RejoinState::Connected&&!s.running);assert(owner.step(1050001,true,true)&&s.running);
    assert(join.begin(2000000,true,"third","anotherpass"));join.poll(32000000,true,true);assert(join.state()==RejoinState::Restoring&&r.name=="new"&&!s.running);
    r.current.ipv4=3;join.poll(32000001,true,true);join.poll(32250001,true,true);assert(join.state()==RejoinState::Restored&&r.pass=="newpassword");
    assert(join.begin(33000000,true,"fourth","fourthpass"));join.poll(33000001,true,false);assert(join.state()==RejoinState::Restoring&&r.name=="new");join.poll(63000001,true,false);assert(join.state()==RejoinState::Failed&&!r.enabled);
    assert(r.prepare("old","oldpassword")&&owner.start(64000000));r.current.ipv4=4;assert(owner.step(64000001,true,true));assert(join.begin(64000002,true,"new","newpassword"));join.poll(64000003,false,true);assert(join.state()==RejoinState::Failed&&!r.enabled);
    assert(r.prepareDiscovery()&&join.beginFirst(65000000,true,"first","firstpassword"));join.poll(95000000,true,true);assert(join.state()==RejoinState::Restored&&r.discovery()&&owner.state()==StationState::Disabled);
    assert(join.beginFirst(96000000,true,"first","firstpassword"));r.current.ipv4=5;join.poll(96000001,true,true);join.poll(96250001,true,true);assert(join.state()==RejoinState::Connected&&!r.discovery()&&r.name=="first");
    bool keys[127]{};for(unsigned c=10;c<=46;++c)for(bool upper:{false,true})for(bool symbols:{false,true}){auto k=wifiKeyboardKey(c,upper,symbols);assert(k>=32&&k<=126);keys[unsigned(k)]=true;}for(unsigned c=32;c<=126;++c)assert(keys[c]);assert(!wifiKeyboardKey(9,false,false)&&!wifiKeyboardKey(47,true,true));
    const PhaseLimits l{12,12,100,200,180000,85,98};ProfileLibrary bank(l,NativeFactoryProfiles,NativeFactoryCount);assert(bank.factoryCount()==5&&bank.count()==0);
    std::cout<<"PASS: session join verification, service withdrawal, exact association, rollback, timeout, busy-machine cancellation, permission revocation, full printable ASCII keyboard, five factory records admitted.\n";
}
