#include "ProfileSlotIo.h"
#include "ProfileApi.h"
#include "ShadowTransaction.h"
#include <cassert>
#include <iostream>
#include <random>
#include <string>
using namespace gaggia::target;
using namespace gaggia::control;
using namespace gaggia::simulation;
constexpr PhaseLimits limits{12,12,100,200,180000,85,98};
constexpr PhaseLimits oldLimits{12,12,100,200,180000};
using Image=std::array<uint8_t,ProfileLibrary::MaxImage>;
static NativeRecipe recipe(){NativeRecipe r{};assert(r.name.assign("Temperature",11));r.program.count=3;r.program.temperatureC=92;
    for(auto& p:r.program.phases){p.end=2;p.stop.timeMs=500;}
    r.program.phases[0].temperatureC=98;r.program.phases[1].temperatureC=85;return r;}
static std::string encode(const NativeRecipe& r,PhaseLimits l=limits){std::array<char,16384> out{};size_t n=0;assert(NativeProfileJson::encode(r,l,out.data(),out.size(),n)==NativeJsonResult::Ok);return {out.data(),n};}
static std::string replace(std::string s,const std::string& a,const std::string& b){auto p=s.find(a);assert(p!=std::string::npos);s.replace(p,a.size(),b);return s;}
static size_t image(const ProfileLibrary& b,Image& out){size_t n=0;assert(b.encode(out.data(),out.size(),n));return n;}
static void formats(){
    auto r=recipe();auto v1=r;v1.program.temperatureC=-1;for(auto& p:v1.program.phases)p.temperatureC=-1;
    auto old=encode(v1,oldLimits);
    // Golden v1 bytes produced independently from the unchanged WP37 source.
    assert(old==R"GOLD({"format":"gaggia-native-v1","name":"Temperature","stop":[-1,-1,-1],"phases":[{"predictive":[false,false,false,false,0,0,0],"target":[-1,2,-1,4,0],"stop":[500,-1,-1,-1,-1,-1,-1]},{"predictive":[false,false,false,false,0,0,0],"target":[-1,2,-1,4,0],"stop":[500,-1,-1,-1,-1,-1,-1]},{"predictive":[false,false,false,false,0,0,0],"target":[-1,2,-1,4,0],"stop":[500,-1,-1,-1,-1,-1,-1]}]})GOLD");auto json=encode(r);assert(json.find("\"temperature_c\":92,\"phase_temperatures_c\":[98,85,-1]")!=std::string::npos);
    NativeRecipe decoded{};auto parse=[&](const std::string& text,PhaseLimits l=limits){return NativeProfileJson::decode(text.data(),text.size(),l,decoded)==NativeJsonResult::Ok;};
    assert(parse(old,oldLimits)&&encode(decoded)==old);assert(parse(json)&&encode(decoded)==json);assert(!parse(json,oldLimits)&&encode(decoded)==json);
    for(const auto& bad:{replace(json,"\"temperature_c\":92","\"temperature_c\":0"),replace(json,"\"temperature_c\":92","\"temperature_c\":84.5"),replace(json,"\"temperature_c\":92","\"temperature_c\":98.5"),replace(json,"\"temperature_c\":92","\"temperature_c\":null"),replace(json,"[98,85,-1]","[98,85]"),replace(json,"[98,85,-1]","[98,85,-1,92]"),replace(json,"[98,85,-1]","[98,99,-1]"),replace(json,"[98,85,-1]","[98,0,-1]"),replace(json,"gaggia-native-v2","gaggia-native-v1"),replace(json,"\"temperature_c\":92","\"temperature_c\":92,\"temperature_c\":93"),replace(json,"\"temperature_c\":92,", ""),replace(replace(json,"\"temperature_c\":92","\"temperature_c\":-1"),"[98,85,-1]","[-1,-1,-1]")})assert(!parse(bad)&&encode(decoded)==json);
    for(size_t i=0;i<json.size();++i)assert(!parse(json.substr(0,i))&&encode(decoded)==json);
    // Object order independent: phase temperature list can precede phases.
    auto prefix=json.substr(0,json.find(",\"temperature_c\""));auto tail=json.substr(prefix.size()+1);tail.pop_back();assert(parse("{"+tail+","+prefix.substr(1)+"}")&&encode(decoded)==json);
    std::mt19937 rng(38);std::uniform_real_distribution<float> t(85,98);unsigned phases=0;
    for(unsigned i=0;i<1000;++i){auto p=r;p.program.count=1+i%16;p.program.temperatureC=i%2?t(rng):-1;for(size_t j=0;j<p.program.count;++j){p.program.phases[j].end=2;p.program.phases[j].stop.timeMs=1000;p.program.phases[j].temperatureC=j==0||j%2?t(rng):-1;}const auto doc=encode(p);assert(parse(doc)&&encode(decoded)==doc);phases+=p.program.count;}
    ProfileLibrary b(limits),scratch(limits),recovered(limits),disabled(oldLimits);uint32_t id=0;Image a{},c{},d{};
    assert(b.create(0,v1.name,v1.program,id)==ProfileResult::Ok&&id==1);auto n=image(b,a);assert(a[3]=='1'&&recovered.restore(a.data(),n,scratch)&&image(recovered,d)==n&&!std::memcmp(a.data(),d.data(),n));
    const std::string expectedHex="47504c31010000000200000001000000000000000000000000000000000000000001000000010000000b54656d706572617475726503ffffffff000080bf000080bf00000000000000000000000000000080bf00000040000080bf0400000000f4010000000080bf000080bf000080bf000080bf000080bf000080bf00000000000000000000000000000080bf00000040000080bf0400000000f4010000000080bf000080bf000080bf000080bf000080bf000080bf00000000000000000000000000000080bf00000040000080bf0400000000f4010000000080bf000080bf000080bf000080bf000080bf000080bfce09c699";std::string actualHex;const char* hex="0123456789abcdef";for(size_t i=0;i<n;++i){actualHex+=hex[a[i]>>4];actualHex+=hex[a[i]&15];}assert(actualHex==expectedHex);
    assert(b.create(1,r.name,r.program,id)==ProfileResult::Ok&&id==2);auto m=image(b,c);assert(c[3]=='2'&&recovered.restore(c.data(),m,scratch)&&image(recovered,d)==m&&!std::memcmp(c.data(),d.data(),m));assert(recovered.find(1)->program.temperatureC==-1&&recovered.find(2)->program.phases[1].temperatureC==85);assert(!disabled.restore(c.data(),m,scratch)&&!disabled.count());
    for(size_t cut=0;cut<m;++cut)assert(recovered.recover(a.data(),n,c.data(),cut,scratch)==ProfileLibrary::Recovery::First&&recovered.generation()==1);
    assert(recovered.recover(a.data(),n,c.data(),m,scratch)==ProfileLibrary::Recovery::Second&&recovered.generation()==2);
    for(size_t bit=0;bit<m*8;++bit){c[bit/8]^=uint8_t(1u<<(bit%8));assert(!recovered.restore(c.data(),m,scratch)&&recovered.generation()==2);c[bit/8]^=uint8_t(1u<<(bit%8));}
    assert(b.erase(2,2,1)==ProfileResult::Ok);auto k=image(b,d);assert(d[3]=='1'&&k==n);assert(disabled.restore(d.data(),k,scratch));
    ProfileLibrary full(limits);char name[96];std::memset(name,'x',sizeof name);assert(r.name.assign(name,sizeof name));r.program.count=16;for(auto& p:r.program.phases){p.end=2;p.stop.timeMs=1000;p.temperatureC=92;}
    for(unsigned i=0;i<8;++i)assert(full.create(full.generation(),r.name,r.program,id)==ProfileResult::Ok);
    assert(image(full,c)==ProfileLibrary::MaxImage&&recovered.restore(c.data(),c.size(),scratch));
    std::cout<<"1000 v2 native round trips, "<<phases<<" phases, "<<json.size()<<" truncated JSON prefixes, "<<m<<" mixed-version journal cut prefixes, "<<m*8<<" image bit flips, full v2 image and v1 downgrade after explicit removal of overrides passed.\n";
}
static void control(){
    for(unsigned rate:{50u,60u,100u,120u}){
        MachineSettings cfg{{1,170,-.2f,12,150000,30000,20000,20000,180000000},{rate==50||rate==100?50u:60u,.27f,-.2f,12},50000,120000,limits,{93,140,11,2,3,100,2,4,false,true,900000000},{3000000,8000000,1000000,85,4},50000};
        MachineShadow machine(cfg);ProfileLibrary bank(limits);ProfileSelection channel;uint32_t id=0,ticket=0;SelectionReceipt receipt{};auto r=recipe();assert(bank.create(0,r.name,r.program,id)==ProfileResult::Ok);assert(machine.load(r.program));
        LineTiming t{};assert(timingFor(rate,t));ShadowPump pump;assert(pump.reset(0));uint64_t now=0;for(int i=0;i<33;++i){now+=t.nominalUs;pump.edge(now,[](uint64_t){return true;});}
        uint64_t edge=now+t.nominalUs,alarm=UINT64_MAX,ctl=now;bool brew=false;float temp=92;unsigned seen=0;uint64_t observations=0;
        auto step=[&](){now=std::min({edge,alarm,ctl});if(now==alarm){pump.expired(now);alarm=UINT64_MAX;}if(now==edge){pump.edge(now,[](uint64_t){return true;});if(pump.stats().pending)alarm=now+t.gateUs;edge+=t.nominalUs;}if(now==ctl){MachineInput in{{temp,now,true},{3,now,true},brew?Selection::Brew:Selection::None,brew,false};channel.consume(machine,in);ShadowTransaction tx(now,pump.stats());machine.tick(now,in,tx);assert(tx.commit(now,20000,pump));ctl+=5000;
            if(machine.view().mode==MachineMode::Brew){const auto phase=machine.phase();assert(phase<3);assert(machine.brewTemperature()==(phase==0?98:phase==1?85:92));seen|=1u<<phase;if(phase==0)assert(machine.view().grant.demand.heat);if(phase==1)assert(!machine.view().grant.demand.heat);++observations;}}
            assert(pump.stats().fault==ShadowFault::None);};
        auto until=[&](MachineMode mode,uint64_t span){uint64_t end=now+span;while(machine.view().mode!=mode&&now<end)step();assert(machine.view().mode==mode);};
        until(MachineMode::Idle,100000);assert(machine.idleTemperature()==92&&!machine.view().grant.demand.heat);
        assert(channel.submit(bank,1,id,1,ticket)==ProfileResult::Ok);auto changed=r.program;changed.temperatureC=95;changed.phases[0].temperatureC=85;assert(bank.replace(1,id,1,r.name,changed)==ProfileResult::Ok);step();while(!channel.take(receipt))step();assert(receipt.result==SelectionResult::Applied&&receipt.recipe.revision==1&&machine.idleTemperature()==92);
        brew=true;until(MachineMode::Brew,100000);assert(channel.submit(bank,2,id,2,ticket)==ProfileResult::Ok);while(!channel.take(receipt))step();assert(receipt.result==SelectionResult::Busy&&machine.idleTemperature()==92);
        until(MachineMode::ShotComplete,2000000);assert(seen==7&&observations>=290);brew=false;until(MachineMode::Idle,100000);assert(channel.submit(bank,2,id,2,ticket)==ProfileResult::Ok);while(!channel.take(receipt))step();assert(receipt.result==SelectionResult::Applied&&machine.idleTemperature()==95);
        assert(channel.submitManual(2,0,ticket)==ProfileResult::Ok);while(!channel.take(receipt))step();assert(receipt.result==SelectionResult::Applied&&machine.manualSelected()&&machine.idleTemperature()==93&&machine.brewTemperature()==93);
        auto invalid=r.program;invalid.temperatureC=99;assert(!machine.load(invalid)&&machine.manualSelected());
        auto narrow=cfg;narrow.policy.maxTemperature=97;MachineShadow reject(narrow);assert(!reject.load(r.program));
    }
    ThermalSettings cfg{93,140,11,2,3,100,2,4,true,true,900000000};ThermalPlan a(cfg),b(cfg);unsigned compared=0;
    for(uint64_t n=0;n<10000000;n+=1000){auto mode=ThermalMode((n/1000000)%4);float temp=float(80+n/1000%60),pressure=float(n/1000%12),flow=float(n/1000%8);auto x=a.step(n,mode,temp,pressure,flow);auto y=b.step(n,mode,temp,pressure,flow,(mode==ThermalMode::Brew||mode==ThermalMode::Idle)?93.f:-1.f);assert(x.valid==y.valid&&x.heat==y.heat&&x.pump==y.pump&&x.steamTimedOut==y.steamTimedOut);++compared;}
    ThermalPlan wave(cfg);assert(!wave.step(0,ThermalMode::Brew,92,0,0,92).heat);assert(wave.step(26000,ThermalMode::Brew,92,0,0,92).heat);assert(!wave.step(27000,ThermalMode::Brew,92,0,0,91).heat); // changed target cannot carry old ON pulse
    std::cout<<"Four complete temperature-aware extraction traces (50/60/100/120 Hz), phase inheritance, selected-revision isolation, active selection rejection, manual fallback, machine envelope rejection and "<<compared<<" default-target thermal decisions passed.\n";
}
static void api(){auto r=recipe();auto json=encode(r);ProfileLibrary b(limits);ProfileSelection selection;ProfileApi api(b,selection,limits,{100,1000000});char out[16384]{};VerifiedAccess owner{true,true,true,true,true};
    auto call=[&](ApiMethod m,const char* p,std::string_view body={},VerifiedAccess access={true,true,true,true,true}){return api.handle({m,p,"application/json",body},access,1,out,sizeof out);};
    assert(call(ApiMethod::Post,"/api/v1/profiles/0",json,{true,true,false,true,true}).status==403&&!b.count());assert(call(ApiMethod::Post,"/api/v1/profiles/0",json,owner).status==201);auto reply=call(ApiMethod::Get,"/api/v1/profiles/1/1/1");assert(reply.status==200&&std::string(out,reply.length)==json);assert(call(ApiMethod::Put,"/api/v1/profiles/1/1/1",replace(json,"[98,85,-1]","[98,99,-1]")).status==400&&b.generation()==1);assert(call(ApiMethod::Put,"/api/v1/profiles/1/1/1",replace(json,"[98,85,-1]","[97,85,-1]")).status==200&&b.find(1)->program.phases[0].temperatureC==97);std::cout<<"Authenticated API v2 create/read/update and invalid/unauthorized write rejection passed.\n";
}
int main(){formats();control();api();}
