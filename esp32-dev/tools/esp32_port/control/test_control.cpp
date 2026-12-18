#include "ControlPrimitives.h"
#include "../psm/PumpTimingModel.h"
#include <cassert>
#include <iostream>
using namespace gaggia::control;
using gaggia::simulation::PumpTimingModel;
// Synthetic harness limits, NEVER production settings.
const Policy p{1,150,-1,12,120000,25000,15000,10000,1000000};
Inputs good(uint64_t t,bool enable=true){return {{93,t,true},{5,t,true},enable,true,false};}
void off(Grant g){assert(!g.allowed && !g.demand.heat && !g.demand.valve && g.demand.pump==0);}
int main(){
    for(unsigned v=0;v<4096;++v){auto d=pressure1015(v<<4,true);int signedV=v>=2048?int(v)-4096:int(v);assert(d.valid&&d.value==(signedV-166)/111.11f);}
    for(unsigned v=0;v<16384;++v){auto d=temperature31855(v<<18,true);int signedV=v>=8192?int(v)-16384:int(v);assert(d.valid&&d.value==signedV*.25f);}
    for(unsigned bit:{0,1,2,3,16,17})assert(!temperature31855(1u<<bit,true).valid);
    assert(!temperature31855(0,false).valid&&!pressure1015(0,false).valid&&!pressure1015(1,true).valid);
    assert(pressure1015(166<<4,true).value==0);
    Periodic s; assert(!s.start(0,0));assert(s.start(0,5000)); assert(!s.poll(4999).due);assert(s.poll(5000).due);auto r=s.poll(22001);assert(r.due&&r.missed==2&&r.late==12001);assert(!s.poll(22002).due);assert(s.poll(25000).due);assert(s.poll(24999).error);assert(!s.start(UINT64_MAX,1));
    assert(s.start(UINT64_MAX-2,1));assert(s.poll(UINT64_MAX-1).due);assert(s.poll(UINT64_MAX).error);
    const Demand on{50,true,true};
    Supervisor a(p);off(a.step(0,good(0),on));assert(!a.prepare(1,good(1)));assert(a.prepare(2,good(2,false)));auto g=a.step(3,good(3),on);assert(g.allowed&&g.expires==10003);assert(atTime(g,2).pump==0&&atTime(g,10003).pump==0&&atTime(g,10002).pump==50);
    off(a.step(15004,good(15004),on));assert(a.fault()==Fault::Deadline);off(a.step(15005,good(15005),on));assert(a.prepare(15006,good(15006,false)));
    for(int mode=0;mode<10;++mode){Supervisor b(p);assert(b.prepare(0,good(0,false)));auto x=good(1);auto d=on;
      switch(mode){case 0:x.pressure.valid=false;break;case 1:x.temperature.value=std::numeric_limits<float>::quiet_NaN();break;case 2:x.pressure.value=13;break;case 3:x.temperature.time=2;break;case 4:x.lineQualified=false;break;case 5:d.pump=101;break;case 6:d.pump=std::numeric_limits<float>::infinity();break;case 7:x.stop=true;break;case 8:x.temperature.value=151;break;case 9:d.pump=-1;break;}
      off(b.step(1,x,d));assert(b.fault()!=Fault::None);off(b.step(2,good(2),on));}
    Supervisor b(p);assert(b.prepare(30000,good(30000,false)));auto x=good(30001);x.pressure.time=5002;g=b.step(30001,x,on);assert(g.allowed&&g.expires==30002);off(b.step(30003,x,on));assert(b.fault()==Fault::Sensor);
    Supervisor c(p);assert(c.prepare(0,good(0,false)));for(uint64_t t=1;t<1000001;t+=5000)assert(c.step(t,good(t),on).allowed);off(c.step(1000001,good(1000001),on));assert(c.fault()==Fault::Session);
    // End-to-end simulated coordinator: refresh authorized demand; stop must
    // cancel PSM, not just wait for a future edge. No hardware is addressed.
    Supervisor d(p);PumpTimingModel pump;assert(d.prepare(0,good(0,false)));assert(pump.configure(120,0));unsigned pulses=0;
    for(uint64_t t=1;t<50000;t+=1){if(t%1000==1){g=d.step(t,good(t),on);assert(g.allowed);assert(pump.authorize(t,g.expires-t));assert(pump.command(t,static_cast<unsigned>(g.demand.pump)));}if(t%8333==0){auto e=pump.edge(t);pulses+=e.gate;}else pump.advance(t);}
    assert(pulses>0);x=good(50000);x.stop=true;off(d.step(50000,x,on));pump.stop(50000);assert(!pump.gate()&&!pump.armed());assert(!pump.edge(58331).gate);
    std::cout<<"PASS: 4096 ADS1015 codes, 16384 MAX31855 codes, scheduler, supervisor faults and integrated PSM simulation\n";
}
