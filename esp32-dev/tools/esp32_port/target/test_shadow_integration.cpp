// Integrated virtual-time test of the *portable* WP06 modules. Synthetic limits.
#include "ShadowPump.h"
#include "LocalInputs.h"
#include "../control/ServicePrimitives.h"
#include <cassert>
#include <iostream>
using namespace gaggia::target;
using namespace gaggia::control;
using gaggia::simulation::LineTiming;
using gaggia::simulation::timingFor;
enum class Case { Normal, Release, Conflict, BadSample, StaleSample, LostAck, LateAck, LostLine, Stall, BootHeld };
// Deliberately no physical meaning assigned to these fixture values.
constexpr Policy policy{1,150,-1,12,150000,25000,15000,10000,500000};
void test(unsigned rate,Case scenario){
    LineTiming t{};assert(timingFor(rate,t));
    ShadowPump pump;assert(pump.reset(0));
    LocalInputs switches(20000);SampleReceiver pressure,temperature;
    Supervisor supervisor(policy);StorageArbiter storage;
    SamplePublication p{1,{5,0,true}},temp{1,{93,0,true}};
    uint64_t next=t.nominalUs,alarm=0;
    const uint64_t start=34*t.nominalUs+100000, inject=start+100000, end=inject+100000;
    bool prepared=false,everActive=false,terminated=false,delayed=false;
    unsigned accepted=0;
    for(uint64_t now=1;now<=end;++now){
        const bool after=now>=inject;
        if(now%10000==0&&!(after&&scenario==Case::StaleSample))p={p.sequence+1,{5,now,!(after&&scenario==Case::BadSample)}};
        if(now%70000==0)temp={temp.sequence+1,{93,now,true}};
        if(alarm==now){
            if(after&&scenario==Case::LostAck){alarm=0;} // no callback
            else if(after&&scenario==Case::LateAck&&!delayed){alarm=now+251;delayed=true;}
            else {pump.expired(now);alarm=0;}
        }
        if(now==next){
            next+=t.nominalUs;
            if(!(after&&scenario==Case::LostLine))pump.edge(now,[&](uint64_t width){assert(!alarm);alarm=now+width;return true;});
        }
        if(now%1000==0 && !(after&&scenario==Case::Stall)){
            pump.poll(now);
            bool brew=scenario==Case::BootHeld||now>=start;
            if(after&&scenario==Case::Release)brew=false;
            auto selection=switches.sample(now,brew,after&&scenario==Case::Conflict,false);
            auto st=pump.stats();
            Inputs input{temperature.consume(now,temp),pressure.consume(now,p),selection==Selection::Brew,st.rate!=0&&st.fault==ShadowFault::None,false};
            if(!prepared&&input.lineQualified&&!input.localEnable){prepared=supervisor.prepare(now,input);}
            // BootHeld is never released. Decoder remains None and no grant is possible.
            if(prepared&&!terminated&&(input.localEnable||everActive)){
                auto grant=supervisor.step(now,input,{60,true,true});
                if(grant.allowed){
                    if(!everActive){assert(storage.beginMachine());everActive=true;storage.requestSave();}
                    assert(!storage.beginFlash(false,false,false));
                    if(pump.command(now,static_cast<unsigned>(grant.demand.pump),grant.expires-now))++accepted;
                    else terminated=true;
                }else if(everActive){pump.command(now,0,0);terminated=true;}
            }
        }
        if(after&&scenario==Case::Stall) pump.poll(now); // virtual independent deadline observer
        // Fault or release must never be followed by another logical gate.
        if(pump.stats().fault!=ShadowFault::None)terminated=true;
        if(terminated)assert(!pump.stats().logicalGate);
        if(pump.stats().logicalGate){assert(everActive);assert(storage.owner()==Access::Machine);}
    }
    if(scenario==Case::BootHeld){assert(!everActive);assert(!accepted);assert(!pump.stats().activations);}
    else {assert(everActive&&accepted);assert(pump.stats().activations>0);assert(terminated==(scenario!=Case::Normal));}
    if(everActive){
        pump.command(end,0,0);
        if(scenario==Case::Normal){
            if(pump.stats().pending){assert(alarm>end);pump.expired(alarm);}
            assert(storage.endMachine(!pump.stats().logicalGate&&!pump.stats().pending));
            // Fixture explicitly certifies safe-to-suspend only in this normal case.
            assert(storage.beginFlash(true,true,false));assert(storage.endFlash(true,true));
        }else{
            if(pump.stats().pending)assert(!storage.endMachine(!pump.stats().logicalGate&&!pump.stats().pending));
            assert(!storage.beginFlash(false,false,false));
        }
    }
}
int main(){unsigned n=0;for(unsigned rate:{50u,60u,100u,120u})for(unsigned c=0;c<=static_cast<unsigned>(Case::BootHeld);++c){test(rate,static_cast<Case>(c));++n;}std::cout<<"PASS: "<<n<<" integrated switch/sample/shadow timer/storage scenarios (virtual time, not target execution)\n";}
