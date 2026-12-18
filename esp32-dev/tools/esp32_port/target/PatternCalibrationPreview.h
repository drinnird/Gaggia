#pragma once
// Maintenance-only matched-pattern preview. Captured activation times must
// come from a trusted electrical-command logger, not requested percentages.
// This result does NOT amend Model; K_pattern remains exactly 1 in replay.
#include "PumpWizardEvidence.h"
#include <algorithm>
namespace gaggia::target::wizard {
struct CadenceRun {Run run{};Measurement measurement{};const uint64_t* activations=nullptr;size_t count=0;};
struct PatternPair {CadenceRun regular{},grouped{};};
struct PatternPreview {double factor=1,oldMeanError=0,newMeanError=0;bool accepted=false;};
inline bool cadence(const CadenceRun& r,const Summary& s,double& spread){
    spread=0;if(!r.activations||r.count!=s.clicks||r.count<3||r.count>MaxDeliveryWindows*4)return false;
    uint64_t prev=s.begin,minGap=UINT64_MAX,maxGap=0;size_t cursor=0;
    const uint64_t base=r.run.initial.total;
    for(size_t i=0;i<r.run.count;++i){const auto& w=r.run.windows[i].count;const uint64_t expected=w.total-base;if(expected>r.count)return false;
        while(cursor<expected){const uint64_t t=r.activations[cursor];if(t<=prev||t>w.timeUs||t<=(i?r.run.windows[i-1].count.timeUs:s.begin))return false;
            if(cursor){const auto gap=t-prev;minGap=std::min(minGap,gap);maxGap=std::max(maxGap,gap);}prev=t;++cursor;}}
    const unsigned hz=s.edgeRate>60?s.edgeRate/2:s.edgeRate;
    if(cursor!=r.count||!hz||minGap==UINT64_MAX||minGap<1000000u/hz)return false;
    spread=double(maxGap)/double(minGap);return finite(spread);
}
// Two training pairs, two independent holdout pairs. Fit only relative grouped
// residual after applying the immutable rate model. Match actual count/time,
// operating rate and pressure range. Caller supplies qualified cadence bounds.
inline bool previewPattern(const PatternPair (&pairs)[4],const Model& model,const Policy& p,const DeliveryPermit& permit,double regularMaxRatio,double groupedMinRatio,PatternPreview& out){
    out={};if(!permit.allowed()||!model.valid(p)||!finite(regularMaxRatio)||!finite(groupedMinRatio)||regularMaxRatio<1||groupedMinRatio<=regularMaxRatio)return false;
    double ratios[2]{},predicted[2]{},actual[2]{},uncertainty[2]{};uint64_t priorId=model.lastTrainingId,priorEnd=model.lastTrainingEnd;
    for(size_t i=0;i<4;++i){const auto& pair=pairs[i];Summary a{},b{};Normalized x{},y{};double regular=0,grouped=0;
        if(pair.regular.run.pattern!=Pattern::Regular||pair.grouped.run.pattern!=Pattern::Grouped||!replay(pair.regular.run,model.baseline,p,a,&model)||!replay(pair.grouped.run,model.baseline,p,b,&model)||
           a.id<=priorId||a.begin<=priorEnd||b.id<=a.id||b.begin<=a.end||a.clicks!=b.clicks||a.end-a.begin!=b.end-b.begin||a.minPressure!=b.minPressure||a.maxPressure!=b.maxPressure||
           std::fabs(a.meanPressure-b.meanPressure)>0.01||!cadence(pair.regular,a,regular)||!cadence(pair.grouped,b,grouped)||regular>regularMaxRatio||grouped<groupedMinRatio||
           !normalize(pair.regular.measurement,p,x)||!normalize(pair.grouped.measurement,p,y)||a.minRate<model.knots[0].rate||a.maxRate>model.knots[model.count-1].rate||b.minRate<model.knots[0].rate||b.maxRate>model.knots[model.count-1].rate||a.minPressure<model.lowPressure||a.maxPressure>model.highPressure)return false;
        priorId=b.id;priorEnd=b.end;
        // Regular run must already be within accepted accuracy. Avoid
        // explaining rate-model errors as pattern effects.
        if((std::fabs(a.candidateMl-x.ml)+x.uncertaintyMl)/(x.ml-x.uncertaintyMl)>p.maxError)return false;
        const double reference=b.candidateMl*(x.ml/a.candidateMl);
        if(!positive(reference))return false;
        if(i<2)ratios[i]=y.ml/reference;
        else{predicted[i-2]=b.candidateMl;actual[i-2]=y.ml;uncertainty[i-2]=y.uncertaintyMl;}
    }
    const double factor=(ratios[0]+ratios[1])*.5;
    if(!positive(factor)||factor<p.minFactor||factor>p.maxFactor||std::fabs(ratios[0]-ratios[1])/factor>p.maxRepeatSpread)return false;
    double old=0,next=0;for(size_t i=0;i<2;++i){const double before=std::fabs(predicted[i]-actual[i]),after=std::fabs(predicted[i]*factor-actual[i]);const double bound=(after+uncertainty[i])/(actual[i]-uncertainty[i]);if(!finite(bound)||bound>p.maxError||after+2*uncertainty[i]>=before)return false;old+=before/actual[i];next+=bound;}
    if(next/2>p.maxMeanError)return false;
    out={factor,old/2,next/2,true};return true;
}
}
