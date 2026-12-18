#include "DeliveryCalibration.h"
#include <cassert>
#include <iostream>
#include <random>
#include <array>
using namespace gaggia::target;
constexpr DeliveryPermit permit{{true,true,true},true,true};
const FlowPreviewPolicy flowPolicy{{1,1000,2,.004,.0001},100000,25000,100,3,.08};
const WeightPreviewPolicy weightPolicy{{1,200,5,.004,.0001},.6,1.4,1,200};
// Independent double-precision expression of the existing pressure curve,
// with a separately chosen synthetic true zero-flow term. No PumpRegulation
// or FlowAccounting used to generate reference volumes.
static double referencePerClick(double p,double zero,unsigned hz){
    return (zero-.045-.024*p-.0015*p*p+.000685*p*p*p-.000045*p*p*p*p)*60.0/hz;
}
struct FlowFixture {
    static constexpr size_t Windows=600;
    std::array<std::array<FlowEvidenceWindow,Windows>,DeliveryRuns> windows{};
    FlowEvidenceRun runs[DeliveryRuns]{};
    PumpCalibration baseline;
    FlowFixture(unsigned rate,float truth):baseline{rate>60?rate/2:rate,.27f,-.2f,12.f}{
        for(size_t i=0;i<DeliveryRuns;++i){const auto start=1000000ULL+i*32000000ULL;uint64_t total=700+i*2000;double volume=0;
            auto& r=runs[i];r.id=i+1;r.initial={start,total,true,rate};r.windows=windows[i].data();r.count=Windows;r.referenceStart=start;
            const float p=float(2+3*(i%3))+(i>=3?.25f:0.f);
            for(size_t j=0;j<Windows;++j){const auto t=start+(j+1)*50000;const unsigned clicks=(j+i)%4==0?0:((j+i)%3==0?1:2);total+=clicks;
                const float pressure=p+float(int(j%5)-2)*.025f;windows[i][j]={{t,total,true,rate},{pressure,t-5000,true}};volume+=clicks*referencePerClick(pressure,truth,baseline.mainsHz);}
            r.referenceEnd=windows[i].back().count.timeUs;r.referenceMl=volume;
        }
    }
};
static void massFixture(WeightEvidenceRun (&runs)[DeliveryRuns],double gain){
    for(size_t i=0;i<DeliveryRuns;++i){auto& r=runs[i];r.id=i+1;r.begin=1000+i*40000000ULL;r.end=r.begin+30000000;r.predictionAt=r.end;r.referenceStart=r.begin;r.referenceEnd=r.end;
        r.prediction.valid=r.prediction.output=true;r.prediction.clicks=450+i*30;r.prediction.weight=float(18+6*i);r.referenceGrams=r.prediction.weight*gain;}
}
extern "C" unsigned gaggia_delivery_calibration_link_check(bool,const DeliveryPermit&,const PumpCalibration&,const FlowPreviewPolicy&,const WeightPreviewPolicy&,const FlowEvidenceRun*,const WeightEvidenceRun*,size_t,DeliveryPreview&);
static void modelRecovery(){
    std::mt19937 rng(13742);unsigned flowRuns=0,weightRuns=0;uint64_t windows=0;
    for(unsigned i=0;i<1000;++i){const unsigned rates[]{50,60,100,120};const float truth=.27f+float(int(rng()%81)-40)*.001f;
        FlowFixture f(rates[i%4],truth);auto r=previewFlowDelivery(f.runs,DeliveryRuns,f.baseline,flowPolicy,permit);
        assert(r.status==DeliveryStatus::AcceptedPreview&&std::fabs(r.candidate-truth)<.000001&&r.candidateHoldoutRmse<.0002&&r.candidateHoldoutRmse<=r.legacyHoldoutRmse+1e-6);
        for(size_t j=0;j<DeliveryRuns;++j){assert(std::fabs(r.candidateError[j])<.0002);double expected=0;uint64_t prior=f.runs[j].initial.total;for(const auto& w:f.windows[j]){expected+=(w.count.total-prior)*referencePerClick(w.pressure.value,f.baseline.zeroFlowPerClick,f.baseline.mainsHz);prior=w.count.total;}
            assert(std::fabs(r.legacyError[j]-(expected-f.runs[j].referenceMl))<.0002);}
        flowRuns+=DeliveryRuns;windows+=DeliveryRuns*FlowFixture::Windows;
        const double gain=.75+double(rng()%501)/1000;WeightEvidenceRun mass[DeliveryRuns]{};massFixture(mass,gain);
        auto m=previewPredictiveWeight(mass,DeliveryRuns,weightPolicy,permit);assert(m.status==DeliveryStatus::AcceptedPreview&&std::fabs(m.candidate-gain)<1e-12&&m.candidateHoldoutRmse<1e-10);
        for(size_t j=0;j<DeliveryRuns;++j)assert(std::fabs(m.legacyError[j]-mass[j].prediction.weight*(1-gain))<1e-10);
        weightRuns+=DeliveryRuns;
    }
    std::cout<<"1000 independent synthetic flow fits ("<<flowRuns<<" runs, "<<windows<<" distinct windows across 50/60/100/120 edge rates), 1000 predictive-weight fits ("<<weightRuns<<" paired reference runs) passed.\n";
}
static void invalid(){
    FlowFixture f(100,.29f);WeightEvidenceRun mass[DeliveryRuns]{};massFixture(mass,1.1);
    for(unsigned mask=0;mask<31;++mask){DeliveryPermit denied{{bool(mask&1),bool(mask&2),bool(mask&4)},bool(mask&8),bool(mask&16)};
        assert(previewFlowDelivery(f.runs,DeliveryRuns,f.baseline,flowPolicy,denied).status==DeliveryStatus::Denied);assert(previewPredictiveWeight(mass,DeliveryRuns,weightPolicy,denied).status==DeliveryStatus::Denied);}
    for(unsigned mode=0;mode<20;++mode){FlowFixture bad(100,.29f);auto& r=bad.runs[2];auto& w=bad.windows[2][2];auto policy=flowPolicy;auto baseline=bad.baseline;size_t count=DeliveryRuns;DeliveryStatus expected=DeliveryStatus::InvalidEvidence;
        switch(mode){case 0:r.id=bad.runs[1].id;break;case 1:r.referenceStart++;break;case 2:r.referenceEnd++;break;case 3:r.windows=nullptr;break;case 4:r.count=MaxDeliveryWindows+1;break;case 5:r.count=0;break;case 6:w.count.valid=false;break;case 7:w.count.total=0;break;case 8:w.count.total+=1000;break;case 9:w.count.edgeRate=120;break;case 10:w.pressure.time=w.count.timeUs+1;break;case 11:w.pressure.time-=50000;break;case 12:w.pressure.failure=gaggia::control::SampleFailure::Transport;break;case 13:w.pressure.value=NAN;break;case 14:r.referenceMl=INFINITY;break;case 15:count=5;break;case 16:policy.minPressureSpan=11;expected=DeliveryStatus::InsufficientCoverage;break;case 17:policy.maxZeroFlowShift=.001;expected=DeliveryStatus::ModelOutsidePolicy;break;case 18:bad.runs[5].referenceMl+=10;expected=DeliveryStatus::Residual;break;case 19:baseline.mainsHz=45;break;}
        auto result=previewFlowDelivery(bad.runs,count,baseline,policy,permit);assert(result.status==expected&&result.candidate==0);}
    for(unsigned mode=0;mode<16;++mode){WeightEvidenceRun bad[DeliveryRuns]{};massFixture(bad,1.1);auto& r=bad[2];auto policy=weightPolicy;size_t count=DeliveryRuns;auto expected=DeliveryStatus::InvalidEvidence;
        switch(mode){case 0:r.id=bad[1].id;break;case 1:r.begin=bad[1].end;break;case 2:r.end=r.begin;break;case 3:r.predictionAt++;break;case 4:r.referenceStart++;break;case 5:r.referenceEnd++;break;case 6:r.prediction.valid=false;break;case 7:r.prediction.output=false;break;case 8:r.prediction.clicks=0;break;case 9:r.prediction.weight=NAN;break;case 10:r.referenceGrams=INFINITY;break;case 11:count=7;break;case 12:policy.fit.minSpan=100;expected=DeliveryStatus::InsufficientCoverage;break;case 13:policy.maxGain=1.01;expected=DeliveryStatus::ModelOutsidePolicy;break;case 14:bad[5].referenceGrams+=5;expected=DeliveryStatus::Residual;break;case 15:policy.minGain=0;break;}
        auto result=previewPredictiveWeight(bad,count,policy,permit);assert(result.status==expected&&result.candidate==0);}
    // A candidate that fits training but worsens validation cannot pass even
    // when a permissive residual bound would otherwise accept every point.
    auto loose=weightPolicy;loose.fit.maxAbsoluteError=100;
    for(size_t i=FitRuns;i<DeliveryRuns;++i)mass[i].referenceGrams=mass[i].prediction.weight;
    assert(previewPredictiveWeight(mass,DeliveryRuns,loose,permit).status==DeliveryStatus::Residual);
    auto flowLoose=flowPolicy;flowLoose.fit.maxAbsoluteError=100;FlowFixture base(100,.27f);
    for(size_t i=FitRuns;i<DeliveryRuns;++i)f.runs[i].referenceMl=base.runs[i].referenceMl;
    assert(previewFlowDelivery(f.runs,DeliveryRuns,f.baseline,flowLoose,permit).status==DeliveryStatus::Residual);
    std::cout<<"31 denied authorization combinations, 36 invalid/insufficient/model/residual cases, and two degraded-holdout rejection checks passed.\n";
}
static void linked(){FlowFixture f(120,.285f);WeightEvidenceRun mass[DeliveryRuns]{};massFixture(mass,.95);DeliveryPreview out{};
    assert(gaggia_delivery_calibration_link_check(false,permit,f.baseline,flowPolicy,weightPolicy,f.runs,nullptr,DeliveryRuns,out)==unsigned(DeliveryStatus::AcceptedPreview));
    assert(gaggia_delivery_calibration_link_check(true,permit,f.baseline,flowPolicy,weightPolicy,nullptr,mass,DeliveryRuns,out)==unsigned(DeliveryStatus::AcceptedPreview));
    assert(gaggia_delivery_calibration_link_check(true,permit,f.baseline,flowPolicy,weightPolicy,nullptr,nullptr,DeliveryRuns,out)==unsigned(DeliveryStatus::InvalidEvidence)&&out.candidate==0);
    assert(gaggia_delivery_calibration_link_check(false,permit,f.baseline,flowPolicy,weightPolicy,f.runs,nullptr,DeliveryRuns-1,out)==unsigned(DeliveryStatus::InvalidEvidence)&&out.candidate==0);
    std::cout<<"Inert replay anchor: both model modes, null evidence, wrong run count and cleared rejected results passed.\n";
}
int main(){modelRecovery();invalid();linked();}
