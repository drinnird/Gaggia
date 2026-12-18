#include "PumpWizardEvidence.h"
#include <cassert>
#include <iostream>
using namespace gaggia::target;
using namespace gaggia::target::wizard;
constexpr DeliveryPermit permitted{{true,true,true},true,true};
const Policy policy{20,5000,30000000,1000000,20000,-.1,.8,1,2000,.01,.7,1.3,2,0,.02,.02,.05};
// Synthetic references calculated independently of FlowAccounting and the
// proposed interpolation. This is not evidence about a physical pump.
static double perClick(double p,unsigned hz){return (.27-.045-.024*p-.0015*p*p+.000685*p*p*p-.000045*p*p*p*p)*60./hz;}
static double trueFactor(double rate,double offset){return offset+.001*rate;}
static Measurement measured(double ml,bool grams){return {grams?Unit::Grams:Unit::Millilitres,TemperatureSource::MeasuredCollection,10+ml*(grams?.998206745:1.),10,.01,20,.1,.001,true,true,true};}
struct Fixture {
    PumpCalibration baseline;std::array<std::array<FlowEvidenceWindow,12>,10> windows{};std::array<Training,10> train{};size_t knots;double offset;
    Fixture(unsigned edge,size_t k,double off):baseline{edge>60?edge/2:edge,.27f,-.2f,12.f},knots(k),offset(off){
        for(size_t i=0;i<k*2;++i){size_t point=i%k;unsigned rate=10+unsigned(point)*10;uint64_t start=1000000+i*14000000,total=500;double volume=0;auto& r=train[i];r.knot=point;r.run={i+1,0,{start,total,true,edge},windows[i].data(),12,Pattern::Regular,true,true,true,true};
            for(size_t j=0;j<12;++j){uint64_t t=start+(j+1)*1000000;float p=j%2?.25f:.15f;total+=rate;windows[i][j]={{t,total,true,edge},{p,t-1000,true}};volume+=rate*perClick(p,baseline.mainsHz)*trueFactor(rate,offset);}
            r.measurement=measured(volume,i%2);}
    }
};
struct VerifyFixture {
    std::array<FlowEvidenceWindow,6> windows{};Plan plan{};Run run{};Measurement measurement{};double old=0,next=0;
    VerifyFixture(const Model& model,unsigned which,double offset){
        const unsigned high=unsigned(model.knots[model.count-1].rate);const unsigned mid=high>30?35:20;
        const unsigned patterns[3][6]={{15,mid,0,high-1,mid,10},{mid,15,0,10,high-1,mid},{high-1,0,mid,10,15,mid}};const auto& rates=patterns[which];uint64_t start=model.lastTrainingEnd+20000000ULL*(which+1),total=200;
        plan.id=100+which;plan.count=6;run={model.lastTrainingId+which+1,plan.id,{start,total,true,model.edgeRate},windows.data(),6,Pattern::Variable,true,true,true,true};
        for(size_t j=0;j<6;++j){unsigned rate=rates[j];uint64_t t=start+(j+1)*1000000;const float p=j%2?.15f:.25f;total+=rate;windows[j]={{t,total,true,model.edgeRate},{p,t-1000,true}};plan.segments[j]={rate?unsigned(rate*100/model.baseline.mainsHz):0,1000000};old+=rate*perClick(p,model.baseline.mainsHz);next+=rate*perClick(p,model.baseline.mainsHz)*trueFactor(rate,offset);}
        measurement=measured(next,which%2);
    }
};
extern "C" unsigned gaggia_pump_wizard_evidence_link_check(const Training*,size_t,size_t,const PumpCalibration&,uint32_t,uint32_t,const Policy&,const DeliveryPermit&,Fit&,Verification*,unsigned,uint64_t,const Plan&,const Run&,const Measurement&);
static void recovery(){
    unsigned training=0,holdouts=0;
    for(unsigned i=0;i<400;++i){const unsigned edges[]{50,60,100,120};const size_t knots=i%2?5:3;const double offset=.82+double(i%40)*.001;
        Fixture f(edges[i%4],knots,offset);Fit fitResult{};assert(fit(f.train.data(),2*knots,knots,f.baseline,1,2,policy,permitted,fitResult));training+=2*knots;for(size_t j=0;j<2*knots;++j){const auto& r=fitResult.runs[j];assert(std::fabs(fitResult.delivery[j].mlPerClick*double(r.clicks)-fitResult.measurements[j].ml)<1e-9);assert(std::fabs(fitResult.delivery[j].mlPerSecond*double(r.end-r.begin)/1e6-fitResult.measurements[j].ml)<1e-9);}
        const auto& m=fitResult.model;for(size_t k=0;k<knots;++k){assert(std::fabs(m.knots[k].factor-trueFactor(m.knots[k].rate,offset))<1e-6);}
        double factor=0;assert(!m.correction(9,.2,factor)&&factor==1);assert(!m.correction(20,8,factor)&&factor==1);assert(!m.correction(51,.2,factor)&&factor==1);
        Verification v[Holdouts];for(unsigned k=0;k<Holdouts;++k){VerifyFixture e(m,k,offset);assert(v[k].begin(m,e.plan,e.run.id,e.run.initial.timeUs-1,policy,permitted));assert(!v[k].measure(e.run.id,e.plan.id,e.measurement,e.run.initial.timeUs,permitted));
            const uint64_t end=e.windows.back().count.timeUs;assert(v[k].freeze(e.run,end,permitted));const auto q=v[k].prediction();assert(std::fabs(q.summary.legacyMl-e.old)<.0001&&std::fabs(q.summary.candidateMl-e.next)<.0001);
            assert(!v[k].measure(e.run.id+1,e.plan.id,e.measurement,end+1,permitted));assert(v[k].measure(e.run.id,e.plan.id,e.measurement,end+1,permitted));assert(v[k].comparison().accepted);assert(!v[k].measure(e.run.id,e.plan.id,e.measurement,end+2,permitted));assert(v[k].prediction().summary.candidateMl==q.summary.candidateMl);++holdouts;}
        assert(acceptedHoldouts(m,v,Holdouts,policy));Verification duplicate[Holdouts]={v[0],v[0],v[2]};assert(!acceptedHoldouts(m,duplicate,Holdouts,policy));auto bad=m;bad.knots[0].factor+=.001;assert(!acceptedHoldouts(bad,v,Holdouts,policy));
    }
    std::cout<<"400 Quick/Comprehensive synthetic model fits; "<<training<<" training runs; "<<holdouts<<" frozen holdouts across 50/60/100/120 Hz event paths passed.\n";
}
static void rejection(){
    Fixture f(100,3,.82);Fit result{};assert(fit(f.train.data(),6,3,f.baseline,1,2,policy,permitted,result));const auto m=result.model;
    for(unsigned mask=0;mask<31;++mask){DeliveryPermit p{{bool(mask&1),bool(mask&2),bool(mask&4)},bool(mask&8),bool(mask&16)};Fit out{};assert(!fit(f.train.data(),6,3,f.baseline,1,2,policy,p,out)&&out.model.revision==0);}
    for(unsigned i=0;i<14;++i){auto x=f.train[0].measurement;switch(i){case 0:x.unit=static_cast<Unit>(255);break;case 1:x.source=static_cast<TemperatureSource>(255);break;case 2:x.gross=NAN;break;case 3:x.tare=x.gross;break;case 4:x.resolution=100;break;case 5:x.collectionC=41;break;case 6:x.temperatureUncertaintyC=-1;break;case 7:x.instrumentUncertainty=-1;break;case 8:x.stable=false;break;case 9:x.independent=false;break;case 10:x.tareConfirmed=false;break;case 11:x.source=TemperatureSource::AssumedAmbient;x.temperatureUncertaintyC=0;break;case 12:x.gross=INFINITY;break;case 13:x.tare=-1;break;}Normalized out{};assert(!normalize(x,policy,out)&&out.ml==0);}
    for(unsigned i=0;i<14;++i){Fixture bad(100,3,.82);auto p=policy;auto& r=bad.train[0].run;switch(i){case 0:r.complete=false;break;case 1:r.unrestricted=false;break;case 2:r.heaterInhibited=false;break;case 3:r.matchedCapture=false;break;case 4:r.initial.valid=false;break;case 5:r.initial.total=UINT64_MAX;break;case 6:r.count=MaxDeliveryWindows+1;break;case 7:bad.windows[0][1].pressure.time=0;break;case 8:bad.windows[0][1].pressure.value=8;break;case 9:bad.windows[0][1].count.total+=1000;break;case 10:bad.train[3].measurement.gross+=5;break;case 11:bad.train[1].run.id=1;break;case 12:p.maxRunUs=11000000;break;case 13:p.maxClicks=10;break;}Fit out{};assert(!fit(bad.train.data(),6,3,bad.baseline,1,2,p,permitted,out)&&out.model.revision==0);}
    // Independent known density values, equivalent mass and volume; declared
    // ambient approximation retains a nonzero uncertainty bound.
    assert(std::fabs(density(0)-.9998428)<1e-6&&std::fabs(density(20)-.9982067)<1e-6&&std::fabs(density(40)-.992215)<2e-6);
    Measurement x=measured(100,false);x.collectionC=35;x.source=TemperatureSource::AssumedAmbient;x.temperatureUncertaintyC=3;x.gross=10+100*density(20)/density(35);Normalized a{},b{};assert(normalize(x,policy,a)&&normalize(measured(100,true),policy,b));assert(std::fabs(a.ml-b.ml)<.0001&&a.assumedTemperature&&a.uncertaintyMl>b.uncertaintyMl);
    for(unsigned i=0;i<10;++i){VerifyFixture e(m,0,.82);Verification v;assert(v.begin(m,e.plan,e.run.id,e.run.initial.timeUs-1,policy,permitted));auto end=e.windows.back().count.timeUs;
        if(i==0){v.cancel();assert(!v.freeze(e.run,end,permitted));continue;}if(i==1)e.run.id++;if(i==2)e.run.planId++;if(i==3)e.run.initial.timeUs--;if(i==4)e.windows[2].count.total++;if(i==5)e.windows[1].pressure.value=9;if(i==6)e.run.count--;if(i==7)end--;if(i==8)e.run.complete=false;if(i==9)e.run.pattern=Pattern::Regular;assert(!v.freeze(e.run,end,permitted));assert(v.state()==VerifyState::Failed);}
    VerifyFixture e(m,0,.82);Verification v;auto end=e.windows.back().count.timeUs;assert(v.begin(m,e.plan,e.run.id,e.run.initial.timeUs-1,policy,permitted));assert(v.freeze(e.run,end,permitted));assert(v.measure(e.run.id,e.plan.id,measured(e.old,false),end+1,permitted)&&!v.comparison().accepted);
    Verification frozen;assert(frozen.begin(m,e.plan,e.run.id,e.run.initial.timeUs-1,policy,permitted));e.plan.segments[0].demand=0;assert(frozen.freeze(e.run,end,permitted));assert(!frozen.measure(e.run.id,e.plan.id,e.measurement,end,permitted)&&frozen.state()==VerifyState::Failed);
    Plan plan{};Run run{};Measurement measurement{};Fit linked{};assert(gaggia_pump_wizard_evidence_link_check(f.train.data(),6,3,f.baseline,1,2,policy,permitted,linked,nullptr,0,0,plan,run,measurement));assert(linked.model.revision==2);
    std::cout<<"31 denied permits, 14 invalid measurements, 14 invalid training cases, 10 interrupted/mismatched verification runs, worse holdout rejection, copied plan and measurement chronology passed.\n";
}
int main(){recovery();rejection();return 0;}
