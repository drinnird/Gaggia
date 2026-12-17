#include "Acquisition.h"
#include "../control/NextionIntake.h"
#include <cassert>
#include <iostream>
#include <vector>
using namespace gaggia::target;
struct FakeAds {
 uint64_t t=100, latency=100; uint16_t cfg=0,raw=166u<<4; bool failWrite=false,failRead=false,wrongCfg=false,regress=false; unsigned reads=0,writes=0;
 uint64_t now(){return t;}
 bool writeRegister(uint8_t reg,uint16_t val){assert(reg==1);++writes;t+=latency;cfg=val;return !failWrite;}
 bool readRegister(uint8_t reg,uint16_t& val){++reads;if(regress)t=0;else t+=latency;val=reg==1?(wrongCfg?0x8583:cfg^0x8000):raw;return !failRead;}
};
struct FakeThermo {uint64_t t=100,latency=10;uint32_t raw=372u<<18;bool fail=false,regress=false;uint64_t now(){return t;}bool readWord(uint32_t& w){w=raw;t=regress?0:t+latency;return !fail;}};
struct FakeUart {std::vector<int> data;size_t i=0;int readByte(){return i<data.size()?data[i++]:-1;}};
int main(){
 {FakeAds b;PressureWorker<FakeAds> w(b);assert(!w.sample(8000).valid);assert(w.configure(8000,2000));assert(b.writes==1&&b.reads==1);assert(!w.sample(8000).valid&&b.reads==1);b.t+=2000;auto s=w.sample(8000);assert(s.valid&&s.value==0&&s.time==2300);b.raw=277u<<4;assert(w.sample(8000).valid);b.wrongCfg=true;assert(!w.sample(8000).valid&&!w.configured());assert(!w.sample(8000).valid);}
 for(int mode=0;mode<5;++mode){FakeAds b;PressureWorker<FakeAds> w(b);b.failWrite=mode==0;b.failRead=mode==1;b.wrongCfg=mode==2;b.latency=mode==3?4000:100;b.regress=mode==4;assert(!w.configure(8000,2000));assert(!w.sample(8000).valid);}
 for(int mode=0;mode<4;++mode){FakeAds b;PressureWorker<FakeAds> w(b);assert(w.configure(8000,2000));b.t+=2000;b.failRead=mode==0;b.latency=mode==1?4000:100;b.raw|=mode==2?1:0;b.regress=mode==3;auto bad=w.sample(8000);assert(!bad.valid);if(mode<2){assert(w.configured()&&bad.failure==gaggia::control::SampleFailure::Transport);b.failRead=false;b.latency=100;assert(w.sample(8000).valid);}else assert(!w.configured());}
 {FakeAds b;PressureWorker<FakeAds> w(b);b.t=UINT64_MAX-1000;assert(!w.configure(8000,2000));}
 {FakeThermo b;auto s=readTemperature(b,100);assert(s.valid&&s.value==93&&s.time==100);b.raw|=1;assert(!readTemperature(b,100).valid);b.raw&=~1u;b.latency=100;assert(!readTemperature(b,100).valid);b.latency=10;b.fail=true;assert(!readTemperature(b,100).valid);b.fail=false;b.regress=true;assert(!readTemperature(b,100).valid);}
 {FakeUart u{{0,0x88,0xff,0xff,0xff}};gaggia::control::DisplayStartup d;assert(d.begin(0,10));assert(pollDisplay(u,d,1,2)==2);assert(d.status()==gaggia::control::DisplayStatus::Waiting);assert(pollDisplay(u,d,2,3)==3);assert(d.status()==gaggia::control::DisplayStatus::SeenStartup);assert(pollDisplay(u,d,3,32)==0);}
 {FakeUart u{{0x88,0xff,0xff,0xff}};gaggia::control::DisplayStartup d;assert(d.begin(0,10));assert(pollDisplay(u,d,10,32)==4);assert(d.status()==gaggia::control::DisplayStatus::TimedOut);}
 std::cout<<"PASS: ADC config/readback, startup wait, no fresh sample on timeout/reset/fault, thermocouple faults, bounded UART polling\n";
}
