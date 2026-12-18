#include "CalibrationEvidence.h"
#include <cassert>
#include <climits>
#include <iostream>
#include <limits>
#include <random>
using namespace gaggia::target;
using K=RawSensorKind;
constexpr CalibrationPermit permit{true,true,true};
constexpr CapturePolicy press{K::Pressure1015,8,1,2046,4,0,12,10000,1000,100000};
constexpr CapturePolicy temp{K::Temperature31855,8,-1000,1000,4,0,120,70000,1000,600000};
constexpr FitPolicy pf{6,0.2,100,125,0.05,32};
constexpr FitPolicy tf{50,0.2,3.8,4.2,0.3,5};
static RawSensorReceipt receipt(K kind,int code,uint64_t time){
    uint32_t word=kind==K::Pressure1015?(uint32_t(code)&0xfff)<<4:(uint32_t(code)&0x3fff)<<18;
    int raw=0;float legacy=0;assert(sensorCode(kind,word,raw,legacy)&&raw==code);
    return {kind,word,{legacy,time,true}};
}
struct FakeAds {
    uint64_t t=100,latency=10;uint16_t cfg=0,raw=166u<<4;bool fail=false,badCfg=false,regress=false;unsigned reads=0,writes=0;
    uint64_t now()const{return t;}
    bool writeRegister(uint8_t reg,uint16_t val){assert(reg==1);++writes;t+=latency;cfg=val;return !fail;}
    bool readRegister(uint8_t reg,uint16_t& val){++reads;t=regress?0:t+latency;val=reg==1?(badCfg?0x8583:cfg^0x8000):raw;return !fail;}
};
struct FakeThermo {
    uint64_t t=100,latency=10;uint32_t raw=372u<<18;bool fail=false,regress=false;unsigned reads=0;
    uint64_t now()const{return t;}
    bool readWord(uint32_t& w){++reads;w=raw;t=regress?0:t+latency;return !fail;}
};
static void equalSample(Sample a,Sample b){assert(a.valid==b.valid&&a.value==b.value&&a.time==b.time&&a.failure==b.failure);}
static void rawAcquisition(){
    FakeAds a,b;PressureWorker<FakeAds> plain(a),capture(b);RawSensorReceipt r=receipt(K::Pressure1015,166,1);
    assert(!capture.sample(8000,&r).valid&&!r.sample.valid&&b.reads==0);
    assert(plain.configure(8000,2000)&&capture.configure(8000,2000));
    assert(!capture.sample(8000,&r).valid&&!r.sample.valid&&b.reads==1);a.t+=2000;b.t+=2000;
    for(unsigned i=0;i<4096;++i){a.raw=b.raw=uint16_t(i<<4);auto p=plain.sample(8000),q=capture.sample(8000,&r);equalSample(p,q);equalSample(q,r.sample);assert(r.kind==K::Pressure1015&&r.word==b.raw&&a.reads==b.reads&&a.writes==b.writes&&a.t==b.t);}
    for(unsigned mode=0;mode<5;++mode){FakeAds d;PressureWorker<FakeAds> worker(d);assert(worker.configure(8000,2000));d.t+=2000;assert(worker.sample(8000,&r).valid&&r.sample.valid);d.fail=mode==0;d.latency=mode==1?4000:10;d.raw|=mode==2?1:0;d.badCfg=mode==3;d.regress=mode==4;assert(!worker.sample(8000,&r).valid&&!r.sample.valid);}
    FakeThermo c,d;for(unsigned i=0;i<16384;++i){c.raw=d.raw=i<<18;auto p=readTemperature(c,1000),q=readTemperature(d,1000,&r);equalSample(p,q);equalSample(q,r.sample);assert(r.kind==K::Temperature31855&&r.word==d.raw&&c.reads==d.reads&&c.t==d.t);}
    for(unsigned mode=0;mode<5;++mode){FakeThermo x;assert(readTemperature(x,1000,&r).valid&&r.sample.valid);x.fail=mode==0;x.latency=mode==1?1000:10;x.raw|=mode==2?1:mode==3?0x20000:0;x.regress=mode==4;assert(!readTemperature(x,1000,&r).valid&&!r.sample.valid);}
    std::cout<<"4096 ADS1015 codes and 16384 MAX31855 codes: identical timestamp, value, validity and bus operation counts with/without optional raw evidence; failed reads clear receipts.\n";
}
static CalibrationPoint collect(const CapturePolicy& p,double reference,int code,uint64_t start,int noise=1){
    CalibrationCapture capture(p);assert(capture.begin(start,reference,permit));
    for(unsigned i=0;i<p.count;++i){const int v=code+(i%2?noise:-noise);uint64_t t=start+i*p.minSpacingUs;assert(capture.observe(t+10,receipt(p.kind,v,t),permit));}
    CalibrationPoint point{};assert(capture.result(point,permit)&&point.mean()==code&&capture.state()==CaptureState::Complete);return point;
}
static void fits(){
    std::mt19937 rng(4517);
    for(unsigned i=0;i<1000;++i){
        const int offset=150+int(rng()%33),slope=105+int(rng()%16);
        CalibrationPoint pts[3]={collect(press,0,offset,1000),collect(press,5,offset+5*slope,1000000),collect(press,10,offset+10*slope,2000000)};
        const auto r=previewCalibration(pts,press,pf,permit);assert(r.status==FitStatus::AcceptedPreview&&r.zeroCode==offset&&r.countsPerUnit==slope);for(unsigned j=0;j<3;++j){assert(std::fabs(r.correctedError[j])<1e-10);const double independent=(pts[j].mean()-166)/double(111.11f)-pts[j].reference;assert(std::fabs(r.legacyError[j]-independent)<1e-10);}
        const int shift=int(rng()%33)-16;CalibrationPoint tp[3]={collect(temp,25,100-shift,1000),collect(temp,60,240-shift,1000000),collect(temp,95,380-shift,2000000)};
        const auto t=previewCalibration(tp,temp,tf,permit);assert(t.status==FitStatus::AcceptedPreview&&t.countsPerUnit==4&&t.temperatureOffset==shift*0.25);for(unsigned j=0;j<3;++j)assert(t.correctedError[j]==0&&t.legacyError[j]==-shift*0.25);
    }
    std::cout<<"1000 synthetic three-reference pressure fits and 1000 thermocouple offset fits passed independent reference calculations (48000 captured samples).\n";
}
extern "C" unsigned gaggia_calibration_link_check(const CapturePolicy&,const FitPolicy&,const CalibrationPermit&,const TimedCalibrationReceipt*,std::size_t,const CalibrationReference (&)[3],CalibrationPreview&);
static void replayFixture(){
    const CalibrationReference refs[3]={{0,1000},{5,1000000},{10,2000000}};
    TimedCalibrationReceipt data[24]{};for(unsigned i=0;i<3;++i)for(unsigned j=0;j<8;++j){const uint64_t t=refs[i].begunAt+j*press.minSpacingUs;data[8*i+j]={receipt(press.kind,166+550*int(i)+(j%2?1:-1),t),t+10};}
    CalibrationPreview out{};assert(gaggia_calibration_link_check(press,pf,permit,data,24,refs,out)==unsigned(FitStatus::AcceptedPreview)&&out.countsPerUnit==110);
    assert(gaggia_calibration_link_check(press,pf,permit,data,23,refs,out)==unsigned(FitStatus::Denied)&&out.status==FitStatus::Denied);
    data[0].receivedAt+=press.maxAgeUs+1;assert(gaggia_calibration_link_check(press,pf,permit,data,24,refs,out)==unsigned(FitStatus::InvalidEvidence)&&out.countsPerUnit==0);
    assert(gaggia_calibration_link_check(press,pf,permit,nullptr,24,refs,out)==unsigned(FitStatus::Denied));
    std::cout<<"Compile-only replay entry: exact receipt count, successful replay, stale evidence and null buffer checks passed.\n";
}
static void deniedAndBad(){
    for(unsigned mask=0;mask<7;++mask){CalibrationPermit denied{bool(mask&1),bool(mask&2),bool(mask&4)};CalibrationCapture c(press);assert(!c.begin(1000,0,denied));assert(c.begin(1000,0,permit));assert(!c.observe(1000,receipt(press.kind,166,1000),denied)&&c.state()==CaptureState::Rejected);CalibrationPoint pts[3]{};assert(previewCalibration(pts,press,pf,denied).status==FitStatus::Denied);}
    for(unsigned mode=0;mode<12;++mode){CalibrationCapture c(press);assert(c.begin(10000,0,permit));auto r=receipt(press.kind,166,10000);uint64_t now=10000;
        switch(mode){case 0:r.sample.valid=false;break;case 1:r.kind=K::Temperature31855;break;case 2:r.word|=1;break;case 3:r.word|=0x10000;break;case 4:r.sample.time=9999;break;case 5:r.sample.time=10001;break;case 6:now=11001;break;case 7:r.sample.value=0.1f;break;case 8:r.sample.value=std::numeric_limits<float>::quiet_NaN();break;case 9:r=receipt(press.kind,2047,10000);break;case 10:r.sample.failure=gaggia::control::SampleFailure::Transport;break;case 11:now=110001;break;}
        assert(!c.observe(now,r,permit)&&c.state()==CaptureState::Rejected);CalibrationPoint out{};assert(!c.result(out,permit));}
    {CalibrationCapture c(press);assert(c.begin(10000,0,permit));assert(!c.begin(10000,5,permit));assert(c.observe(10000,receipt(press.kind,166,10000),permit));assert(!c.observe(10001,receipt(press.kind,166,10001),permit)&&c.state()==CaptureState::Collecting);assert(!c.observe(10002,receipt(press.kind,166,10000),permit)&&c.state()==CaptureState::Rejected);}
    {CalibrationCapture c(press);assert(c.begin(10000,0,permit));assert(c.observe(10000,receipt(press.kind,166,10000),permit));assert(!c.observe(20000,receipt(press.kind,171,20000),permit)&&c.state()==CaptureState::Rejected);c.cancel();assert(c.state()==CaptureState::Idle);}
    {CalibrationCapture c(press);assert(c.begin(10000,0,permit));assert(c.observe(10010,receipt(press.kind,166,10000),permit));assert(!c.observe(10009,receipt(press.kind,166,10009),permit)&&c.state()==CaptureState::Rejected);}
    for(double x:{-1.,13.,std::numeric_limits<double>::quiet_NaN(),std::numeric_limits<double>::infinity()}){CalibrationCapture c(press);assert(!c.begin(1,x,permit));}
    {auto p=press;p.minCode=INT_MIN;assert(!p.valid());p=press;p.count=65;assert(!p.valid());p=press;p.minSpacingUs=UINT64_MAX;assert(!p.valid());p=press;p.kind=static_cast<K>(255);assert(!p.valid());}
    CalibrationPoint pts[3]={collect(press,0,166,1000),collect(press,5,716,1000000),collect(press,10,1266,2000000)};
    assert(previewCalibration(pts,press,pf,permit).status==FitStatus::AcceptedPreview);
    for(unsigned mode=0;mode<9;++mode){CalibrationPoint q[3]={pts[0],pts[1],pts[2]};FitStatus expected=FitStatus::InvalidEvidence;auto fit=pf;
        switch(mode){case 0:q[0].sum=INT64_MAX;break;case 1:q[0].low=INT_MIN;break;case 2:q[1].first=pts[0].last;break;case 3:q[1].reference=0.1;expected=FitStatus::ReferenceSpacing;break;case 4:q[2]=collect(press,10,1000,2000000);expected=FitStatus::Slope;break;case 5:fit.maxAbsOffset=0;q[0]=collect(press,0,175,1000);expected=FitStatus::Offset;break;case 6:q[1]=collect(press,5,740,1000000);expected=FitStatus::Residual;break;case 7:fit.maxResidual=0.001;expected=FitStatus::Residual;break;case 8:q[1].count=7;break;}
        auto r=previewCalibration(q,press,fit,permit);assert(r.status==expected&&r.countsPerUnit==0&&r.zeroCode==0&&r.temperatureOffset==0);}
    {CalibrationPoint q[3]={collect(temp,25,100,1000),collect(temp,60,240,1000000),collect(temp,95,384,2000000)};assert(previewCalibration(q,temp,tf,permit).status==FitStatus::Residual);}
    std::cout<<"7 denied permission masks, 12 invalid receipt cases, duplicate/stale/early receipts, noise, clock rollback, invalid policies, overlapping evidence, span, slope, offset and residual rejection passed.\n";
}
int main(){rawAcquisition();fits();deniedAndBad();replayFixture();}
