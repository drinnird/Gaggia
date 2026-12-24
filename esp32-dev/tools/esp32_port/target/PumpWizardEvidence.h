#pragma once
// WP43 / handoff A: offline evidence only. No task, GPIO, network, storage,
// active calibration or actuator authority. A trusted local service owns the
// immutable evidence spans and validates their provenance before calling.
#include "DeliveryCalibration.h"
#include <array>
#include <algorithm>
namespace gaggia::target::wizard {
constexpr size_t MaxKnots=5,MaxTraining=2*MaxKnots,MaxSegments=16,Holdouts=3;
constexpr double ReferenceC=20.;
inline bool finite(double x){return std::isfinite(x);}
inline bool positive(double x){return finite(x)&&x>0;}
// NIST GLP 10, eq.1, air-free water approximation, g/mL, 0..40 C.
inline double density(double c){if(!finite(c)||c<0||c>40)return 0;const double x=c-3.983035;return .999974950*(1-x*x*(c+301.797)/(522528.9*(c+69.34881)));}
enum class Unit:uint8_t {Grams,Millilitres};
enum class TemperatureSource:uint8_t {MeasuredCollection,AssumedAmbient};
enum class Pattern:uint8_t {Regular,Grouped,Variable};
struct Measurement {
    Unit unit{};TemperatureSource source{};
    double gross=0,tare=0,resolution=0,collectionC=0,temperatureUncertaintyC=0,instrumentUncertainty=0;
    bool stable=false,independent=false,tareConfirmed=false;
};
struct Normalized {double ml=0,grams=0,uncertaintyMl=0;bool assumedTemperature=false;};
struct DeliveryMetrics {double mlPerClick=0,mlPerSecond=0;};
struct Policy {
    uint64_t minClicks=0,maxClicks=0,maxRunUs=0,maxIntervalUs=0,maxPressureAgeUs=0;
    double lowPressure=0,highPressure=0,minMl=0,maxMl=0,maxRelativeUncertainty=0;
    double minFactor=0,maxFactor=0,minKnotSpacing=0,maxRateSpread=0,maxRepeatSpread=0,maxMeanError=0,maxError=0;
    bool valid(const PumpCalibration& b)const{
        return b.valid()&&minClicks&&maxClicks>=minClicks&&maxRunUs&&maxIntervalUs&&maxIntervalUs<=maxRunUs&&maxPressureAgeUs&&
          finite(lowPressure)&&finite(highPressure)&&lowPressure>=b.minPressure&&highPressure<=b.maxPressure&&highPressure>=lowPressure&&
          positive(minMl)&&finite(maxMl)&&maxMl>=minMl&&positive(maxRelativeUncertainty)&&maxRelativeUncertainty<1&&
          positive(minFactor)&&minFactor<=1&&finite(maxFactor)&&maxFactor>=1&&positive(minKnotSpacing)&&minKnotSpacing<=b.mainsHz&&
          finite(maxRateSpread)&&maxRateSpread>=0&&maxRateSpread<=b.mainsHz&&positive(maxRepeatSpread)&&maxRepeatSpread<1&&
          positive(maxMeanError)&&finite(maxError)&&maxMeanError<=maxError&&maxError<1;
    }
};
inline bool normalize(const Measurement& m,const Policy& p,Normalized& out){
    out={};if(!m.stable||!m.independent||!m.tareConfirmed||(m.unit!=Unit::Grams&&m.unit!=Unit::Millilitres)||
      (m.source!=TemperatureSource::MeasuredCollection&&m.source!=TemperatureSource::AssumedAmbient)||
      !finite(m.gross)||!finite(m.tare)||m.tare<0||m.gross<=m.tare||!positive(m.resolution)||!finite(m.instrumentUncertainty)||m.instrumentUncertainty<0||
      !finite(m.temperatureUncertaintyC)||m.temperatureUncertaintyC<0||(m.source==TemperatureSource::AssumedAmbient&&m.temperatureUncertaintyC<=0))return false;
    const double rho=density(m.collectionC),lo=density(m.collectionC-m.temperatureUncertaintyC),hi=density(m.collectionC+m.temperatureUncertaintyC),ref=density(ReferenceC);
    if(!positive(rho)||!positive(lo)||!positive(hi))return false;
    const double net=m.gross-m.tare,scale=m.unit==Unit::Grams?1/ref:rho/ref;
    const double ml=net*scale;
    // Conservative bound: two readings at +/- half a division each, declared
    // instrument uncertainty for each, plus extrema of density across the
    // declared interval (maximum near 4 C). Not a traceability certificate.
    double temp=0;
    if(m.unit==Unit::Millilitres){double delta=std::fmax(std::fabs(lo-rho),std::fabs(hi-rho));
        if(m.collectionC-m.temperatureUncertaintyC<=3.983035&&m.collectionC+m.temperatureUncertaintyC>=3.983035)delta=std::fmax(delta,std::fabs(density(3.983035)-rho));
        temp=(net+m.resolution+2*m.instrumentUncertainty)*delta/ref;}
    const double uncertainty=(m.resolution+2*m.instrumentUncertainty)*scale+temp;
    if(!positive(ml)||!finite(uncertainty)||!positive(p.minMl)||!finite(p.maxMl)||!positive(p.maxRelativeUncertainty)||p.maxRelativeUncertainty>=1||p.maxMl<p.minMl||ml<p.minMl||ml>p.maxMl||uncertainty/ml>p.maxRelativeUncertainty)return false;
    out={ml,ml*ref,uncertainty,m.source==TemperatureSource::AssumedAmbient};return true;
}
struct Run {
    uint64_t id=0,planId=0;CountSnapshot initial{};const FlowEvidenceWindow* windows=nullptr;size_t count=0;
    Pattern pattern{};bool complete=false,unrestricted=false,heaterInhibited=false,matchedCapture=false;
};
struct Summary {
    uint64_t id=0,begin=0,end=0,clicks=0;unsigned edgeRate=0;Pattern pattern{};
    double legacyMl=0,candidateMl=0,meanRate=0,minRate=0,maxRate=0,minPressure=0,maxPressure=0,meanPressure=0;
};
struct Knot {double rate=0,factor=1;};
struct Model {
    uint32_t revision=0,baselineRevision=0;PumpCalibration baseline{};uint16_t schema=1;
    unsigned edgeRate=0;size_t count=0;std::array<Knot,MaxKnots> knots{};
    uint64_t lastTrainingId=0,lastTrainingEnd=0;double lowPressure=0,highPressure=0;
    // All fields are preview records, never a validated active calibration.
    bool valid(const Policy& p)const{
        if(schema!=1||!revision||!baselineRevision||revision==baselineRevision||!p.valid(baseline)||
           (edgeRate!=baseline.mainsHz&&edgeRate!=2*baseline.mainsHz)||(count!=3&&count!=5)||!lastTrainingId||!lastTrainingEnd||
           !finite(lowPressure)||!finite(highPressure)||lowPressure<p.lowPressure||highPressure>p.highPressure||lowPressure>highPressure)return false;
        for(size_t i=0;i<count;++i){const auto k=knots[i];if(!positive(k.rate)||k.rate>baseline.mainsHz||!finite(k.factor)||k.factor<p.minFactor||k.factor>p.maxFactor||(i&&k.rate-knots[i-1].rate<p.minKnotSpacing))return false;}return true;
    }
    // No extrapolation, pressure-shape modification or pattern coefficient.
    // Caller gets the exact legacy factor 1 outside the observed domain.
    bool correction(double rate,double pressure,double& factor)const{
        factor=1;if(schema!=1||(count!=3&&count!=5)||!finite(rate)||!finite(pressure)||!finite(lowPressure)||!finite(highPressure)||pressure<lowPressure||pressure>highPressure||rate<knots[0].rate||rate>knots[count-1].rate)return false;
        for(size_t i=0;i<count;++i){if(!positive(knots[i].rate)||!positive(knots[i].factor)||(i&&knots[i].rate<=knots[i-1].rate))return false;}
        return interpolateValidated(rate,pressure,factor);
    }
private:
    // Only replay (which validates the immutable model once) and correction
    // may use the fast path. No validation is skipped for untrusted records.
    bool interpolateValidated(double rate,double pressure,double& factor)const{
        factor=1;if(!finite(rate)||!finite(pressure)||pressure<lowPressure||pressure>highPressure||rate<knots[0].rate||rate>knots[count-1].rate)return false;
        for(size_t i=1;i<count;++i){if(rate<=knots[i].rate){const auto a=knots[i-1],b=knots[i];const double next=a.factor+(b.factor-a.factor)*(rate-a.rate)/(b.rate-a.rate);if(!positive(next))return false;factor=next;return true;}}
        return false;
    }
    friend bool replay(const Run&,const PumpCalibration&,const Policy&,Summary&,const Model*,const struct Plan*,bool);
};
struct Segment {unsigned demand=0;uint64_t durationUs=0;};
struct Plan {
    uint64_t id=0;size_t count=0;std::array<Segment,MaxSegments> segments{};
    // Optional counted-volume holdout. Reviewed local plan, not a browser command.
    double targetMl=0,referencePressure=0;unsigned demand=0;size_t knot=0;
    uint64_t hardClicks=0,maxUs=0;
    bool volume()const{return targetMl!=0;}
    bool same(const Plan& b)const{
        if(id!=b.id||count!=b.count||targetMl!=b.targetMl||referencePressure!=b.referencePressure||demand!=b.demand||knot!=b.knot||hardClicks!=b.hardClicks||maxUs!=b.maxUs)return false;
        if(count>MaxSegments)return false;
        for(size_t i=0;i<count;++i)if(segments[i].demand!=b.segments[i].demand||segments[i].durationUs!=b.segments[i].durationUs)return false;
        return true;
    }
    bool valid(const Policy& p,uint64_t& duration)const{
        duration=0;
        if(volume()){
            if(!id||count||!positive(targetMl)||targetMl<p.minMl||targetMl>p.maxMl||!finite(referencePressure)||referencePressure<p.lowPressure||referencePressure>p.highPressure||!demand||demand>100||knot>=MaxKnots||hardClicks<p.minClicks||hardClicks>p.maxClicks||!maxUs||maxUs>p.maxRunUs)return false;
            duration=maxUs;return true;
        }
        if(referencePressure||demand||knot||hardClicks||maxUs||!id||count<4||count>MaxSegments)return false;
        std::array<unsigned,3> levels{};unsigned distinct=0;bool sawOn=false,pause=false,restart=false;
        for(size_t i=0;i<count;++i){const auto s=segments[i];if(s.demand>100||!s.durationUs||s.durationUs>p.maxRunUs-duration)return false;duration+=s.durationUs;
            if(s.demand){if(distinct<levels.size()){bool seen=false;for(unsigned j=0;j<distinct;++j)if(levels[j]==s.demand)seen=true;if(!seen)levels[distinct++]=s.demand;}sawOn=true;if(pause)restart=true;}else if(sawOn)pause=true;}
        return distinct>=3&&restart;
    }
};
inline bool replay(const Run& r,const PumpCalibration& baseline,const Policy& p,Summary& out,const Model* model=nullptr,const Plan* plan=nullptr,bool previousFallback=false){
    out={};if(!p.valid(baseline)||!r.id||!r.initial.valid||!r.windows||!r.count||r.count>MaxDeliveryWindows||!r.complete||!r.unrestricted||!r.heaterInhibited||!r.matchedCapture||
      (r.pattern!=Pattern::Regular&&r.pattern!=Pattern::Grouped&&r.pattern!=Pattern::Variable))return false;
    uint64_t duration=0;if(plan&&(plan->volume()||!plan->valid(p,duration)||r.planId!=plan->id||r.pattern!=Pattern::Variable||r.initial.timeUs>UINT64_MAX-duration))return false;
    if(model&&(!model->valid(p)||r.initial.edgeRate!=model->edgeRate||baseline.mainsHz!=model->baseline.mainsHz||baseline.zeroFlowPerClick!=model->baseline.zeroFlowPerClick||baseline.minPressure!=model->baseline.minPressure||baseline.maxPressure!=model->baseline.maxPressure))return false;
    PumpRegulation pump(baseline);FlowAccounting account(p.maxIntervalUs);if(!account.begin(r.initial))return false;
    Summary s{};s.id=r.id;s.begin=r.initial.timeUs;s.edgeRate=r.initial.edgeRate;s.pattern=r.pattern;s.minRate=baseline.mainsHz;s.minPressure=p.highPressure;s.maxPressure=p.lowPressure;
    uint64_t prior=s.begin,segmentEnd=plan?s.begin+plan->segments[0].durationUs:0,segmentClicks=0;size_t segment=0;double weighted=0;std::array<double,MaxSegments> positiveRates{};size_t rateCount=0;
    for(size_t i=0;i<r.count;++i){const auto& w=r.windows[i];
        if(w.count.timeUs<=prior||w.count.timeUs-s.begin>p.maxRunUs||w.pressure.time<prior||!control::usable(w.pressure,w.count.timeUs,p.maxPressureAgeUs,static_cast<float>(p.lowPressure),static_cast<float>(p.highPressure)))return false;
        const auto f=account.update(w.count,w.pressure.value,pump);if(!f.valid||f.clicks>p.maxClicks-s.clicks)return false;
        const double rate=double(f.clicks)*1000000./double(f.elapsedUs);if(rate>baseline.mainsHz)return false; // reject unresolved boundary-rate ambiguity in preview
        double factor=1;if(model&&f.clicks&&!model->interpolateValidated(rate,w.pressure.value,factor)){if(!previousFallback)return false;factor=1;}
        if(plan){if(segment>=plan->count||w.count.timeUs>segmentEnd||(!plan->segments[segment].demand&&f.clicks))return false;segmentClicks+=f.clicks;
            if(w.count.timeUs==segmentEnd){if(plan->segments[segment].demand){if(!segmentClicks)return false;const double mean=double(segmentClicks)*1000000./double(plan->segments[segment].durationUs);bool unique=true;for(size_t j=0;j<rateCount;++j)if(std::fabs(positiveRates[j]-mean)<p.minKnotSpacing)unique=false;if(unique)positiveRates[rateCount++]=mean;}segmentClicks=0;++segment;if(segment<plan->count)segmentEnd+=plan->segments[segment].durationUs;}}
        s.clicks+=f.clicks;s.legacyMl+=f.ml;s.candidateMl+=double(f.ml)*factor;weighted+=double(w.pressure.value)*double(f.clicks);
        s.minRate=std::fmin(s.minRate,rate);s.maxRate=std::fmax(s.maxRate,rate);s.minPressure=std::fmin(s.minPressure,w.pressure.value);s.maxPressure=std::fmax(s.maxPressure,w.pressure.value);prior=w.count.timeUs;
    }
    if((plan&&(segment!=plan->count||prior-s.begin!=duration||rateCount<3))||s.clicks<p.minClicks||!positive(s.legacyMl)||!positive(s.candidateMl))return false;
    s.end=prior;s.meanRate=double(s.clicks)*1000000./double(s.end-s.begin);s.meanPressure=weighted/double(s.clicks);if(!finite(s.meanPressure))return false;out=s;return true;
}
inline DeliveryMetrics metrics(const Normalized& n,const Summary& s){if(!s.clicks||s.end<=s.begin)return {};return {n.ml/double(s.clicks),n.ml*1000000./double(s.end-s.begin)};}
struct Training {Run run{};Measurement measurement{};size_t knot=0;};
struct Fit {Model model{};std::array<Summary,MaxTraining> runs{};std::array<Normalized,MaxTraining> measurements{};std::array<Measurement,MaxTraining> rawMeasurements{};std::array<DeliveryMetrics,MaxTraining> delivery{};};
inline bool fit(const Training* runs,size_t count,size_t knots,const PumpCalibration& baseline,uint32_t baseRevision,uint32_t revision,const Policy& p,const DeliveryPermit& permit,Fit& out){
    out={};if(!permit.allowed()||!runs||(knots!=3&&knots!=5)||(count!=2*knots&&!(knots==3&&count==9))||!p.valid(baseline))return false;
    const size_t repeats=count/knots;
    // Write the caller-owned result directly; clear it on every failure.
    // Avoid a second full Fit on the service stack and the final large copy.
    struct ClearOnFailure {Fit& value;bool success=false;~ClearOnFailure(){if(!success)value={};}} guard{out};
    auto& f=out;auto& m=f.model;m.revision=revision;m.baselineRevision=baseRevision;m.baseline=baseline;m.count=knots;m.lowPressure=p.highPressure;m.highPressure=p.lowPressure;
    std::array<double,MaxKnots> rates{},ratios{},low{},high{},sumMeasured{},sumPredicted{},minRates{},maxRates{},rateResolution{};std::array<unsigned,MaxKnots> n{};
    for(size_t i=0;i<count;++i){const auto& t=runs[i];auto& s=f.runs[i];auto& v=f.measurements[i];const size_t k=t.knot;f.rawMeasurements[i]=t.measurement;
        if(k>=knots||n[k]>=repeats||t.run.planId||t.run.pattern!=Pattern::Regular||!replay(t.run,baseline,p,s)||!normalize(t.measurement,p,v)||
           s.id<=m.lastTrainingId||(i&&s.begin<=m.lastTrainingEnd)||s.maxRate-s.minRate>p.maxRateSpread||(i&&s.edgeRate!=m.edgeRate))return false;
        if(count==9){uint64_t t0=t.run.initial.timeUs;for(size_t j=0;j<t.run.count;++j){const auto t1=t.run.windows[j].count.timeUs;rateResolution[k]=std::max(rateResolution[k],1000000./double(t1-t0));t0=t1;}}
        f.delivery[i]=metrics(v,s);const double ratio=v.ml/s.legacyMl;if(!positive(ratio)||ratio<p.minFactor||ratio>p.maxFactor)return false;
        if(!n[k]){low[k]=high[k]=ratio;rates[k]=s.meanRate;minRates[k]=s.minRate;maxRates[k]=s.maxRate;}else{minRates[k]=std::min(minRates[k],s.minRate);maxRates[k]=std::max(maxRates[k],s.maxRate);if(std::fabs(rates[k]-s.meanRate)>p.maxRateSpread)return false;low[k]=std::fmin(low[k],ratio);high[k]=std::fmax(high[k],ratio);rates[k]=(rates[k]*n[k]+s.meanRate)/(n[k]+1);}
        ++n[k];ratios[k]+=ratio;sumMeasured[k]+=v.ml;sumPredicted[k]+=s.legacyMl;m.lastTrainingId=s.id;m.lastTrainingEnd=s.end;m.edgeRate=s.edgeRate;
        m.lowPressure=std::fmin(m.lowPressure,s.minPressure);m.highPressure=std::fmax(m.highPressure,s.maxPressure);
    }
    for(size_t k=0;k<knots;++k){if(n[k]!=repeats||!positive(sumPredicted[k])||(high[k]-low[k])/(ratios[k]/repeats)>p.maxRepeatSpread)return false;m.knots[k]={rates[k],sumMeasured[k]/sumPredicted[k]};}
    // Guided counted volumes have real pulse/measurement boundaries, so
    // the outer knots must cover the observed interval rates, not just
    // the averages. One counted pulse per sample is the measured rate
    // resolution; permit that uncertainty only within the reviewed spread.
    // No pressure extrapolation and no extension beyond physical line rate.
    if(count==9){
        const auto last=knots-1;
        m.knots[0].rate=std::max({std::numeric_limits<double>::epsilon(),rates[0]-p.maxRateSpread,minRates[0]-rateResolution[0]});
        m.knots[last].rate=std::min({double(baseline.mainsHz),rates[last]+p.maxRateSpread,maxRates[last]+rateResolution[last]});
    }
    if(!m.valid(p))return false;
    // Re-evaluate training through the exact proposed rate interpolation. A
    // poorly represented run is not accepted merely because its average fits.
    for(size_t i=0;i<count;++i){auto& s=f.runs[i];if(!replay(runs[i].run,baseline,p,s,&m)||std::fabs(s.candidateMl-f.measurements[i].ml)+f.measurements[i].uncertaintyMl>p.maxError*f.measurements[i].ml)return false;}
    guard.success=true;return true;
}
// Single independent training measurement: scale the saved rate curve, or
// create a constant correction in a narrow observed-rate neighborhood if
// there is no saved curve. This remains observation-only; no new pressure
// domain or pump authority is inferred from the single measurement.
inline bool fitQuick(const Training& t,const PumpCalibration& baseline,const Model* prior,uint32_t baseRevision,uint32_t revision,size_t knot,const Policy& p,const DeliveryPermit& permit,Fit& out){
    out={};if(!permit.allowed()||!p.valid(baseline)||!revision||revision==baseRevision||t.run.planId||t.run.pattern!=Pattern::Regular)return false;
    Summary s{};Normalized n{};
    if(!replay(t.run,baseline,p,s,prior)||!normalize(t.measurement,p,n)||s.maxRate-s.minRate>p.maxRateSpread)return false;
    const double scale=n.ml/s.candidateMl;if(!positive(scale)||scale<p.minFactor||scale>p.maxFactor)return false;
    Model m{};
    if(prior){
        if(revision<=prior->revision||baseRevision!=prior->baselineRevision||knot>=prior->count||std::fabs(s.meanRate-prior->knots[knot].rate)>p.maxRateSpread)return false;
        m=*prior;for(size_t i=0;i<m.count;++i)m.knots[i].factor*=scale;
    }else{
        if(knot!=1||s.meanRate-p.minKnotSpacing<=0||s.meanRate+p.minKnotSpacing>baseline.mainsHz)return false;
        m.baseline=baseline;m.baselineRevision=baseRevision;m.edgeRate=s.edgeRate;m.count=3;m.lowPressure=s.minPressure;m.highPressure=s.maxPressure;
        for(size_t i=0;i<3;++i)m.knots[i]={s.meanRate+(double(i)-1)*p.minKnotSpacing,scale};
    }
    m.revision=revision;m.lastTrainingId=s.id;m.lastTrainingEnd=s.end;
    if(!m.valid(p)||!replay(t.run,baseline,p,s,&m)||std::fabs(s.candidateMl-n.ml)+n.uncertaintyMl>p.maxError*n.ml)return false;
    out.model=m;out.runs[0]=s;out.measurements[0]=n;out.rawMeasurements[0]=t.measurement;out.delivery[0]=metrics(n,s);return true;
}
enum class VerifyPurpose:uint8_t {NewCandidate,Existing,Factory};
enum class VerifyState:uint8_t {Idle,AwaitRun,AwaitMeasurement,Compared,Failed};
struct Prediction {uint64_t runId=0,planId=0;uint32_t revision=0,baselineRevision=0;Summary summary{};double legacyGrams=0,candidateGrams=0;};
struct Comparison {Prediction prediction{};Normalized measured{};Measurement rawMeasurement{};DeliveryMetrics delivery{};double legacySignedMl=0,candidateSignedMl=0,legacyRelative=0,candidateRelative=0,upperRelative=0;bool accepted=false;bool recommended=false;};
// One independent verification run. No fit API on this object; model and plan
// are copied before accepting evidence, and prediction is frozen before any
// measurement can enter. A failed/aborted run consumes this transaction.
class Verification {
public:
    VerifyState state()const{return state_;} Prediction prediction()const{return prediction_;} Comparison comparison()const{return comparison_;}
    bool begin(const Model& m,const Plan& plan,uint64_t runId,uint64_t now,const Policy& p,const DeliveryPermit& permit,VerifyPurpose purpose=VerifyPurpose::NewCandidate,const Model* prior=nullptr){
        if(state_!=VerifyState::Idle)return false;
        uint64_t duration=0;if(!permit.allowed()||!m.valid(p)||!plan.valid(p,duration)||!runId||(purpose!=VerifyPurpose::NewCandidate&&purpose!=VerifyPurpose::Existing)||
            (purpose==VerifyPurpose::NewCandidate&&(runId<=m.lastTrainingId||now<m.lastTrainingEnd))){state_=VerifyState::Failed;return false;}
        if(prior&&(!plan.volume()||purpose!=VerifyPurpose::NewCandidate||!prior->valid(p)||prior->revision>=m.revision||prior->baselineRevision!=m.baselineRevision||prior->edgeRate!=m.edgeRate||prior->baseline.mainsHz!=m.baseline.mainsHz||prior->baseline.zeroFlowPerClick!=m.baseline.zeroFlowPerClick||prior->baseline.minPressure!=m.baseline.minPressure||prior->baseline.maxPressure!=m.baseline.maxPressure)){state_=VerifyState::Failed;return false;}
        prior_=prior?*prior:Model{};
        // Compute the verification actuation target from the NEW frozen candidate,
        // not the factory model. Count remains bounded by the reviewed local plan.
        if(plan.volume()){
            if(plan.knot>=m.count){state_=VerifyState::Failed;return false;}
            PumpRegulation pump(m.baseline);double factor=1;
            const double nominalPressure=std::clamp(plan.referencePressure,m.lowPressure,m.highPressure);
            const auto per=pump.perClick(float(nominalPressure));
            if(!per.valid||!m.correction(m.knots[plan.knot].rate,nominalPressure,factor)){state_=VerifyState::Failed;return false;}
            const double clicks=std::round(plan.targetMl/(double(per.value)*factor));
            if(!positive(clicks)||clicks<double(p.minClicks)||clicks>double(plan.hardClicks)||clicks>=double(UINT64_MAX)||clicks/m.knots[plan.knot].rate*1000000.>double(plan.maxUs)){state_=VerifyState::Failed;return false;}
            targetClicks_=uint64_t(clicks);
        }
        model_=m;purpose_=purpose;plan_=plan;policy_=p;runId_=runId;beganAt_=now;state_=VerifyState::AwaitRun;return true;
    }
    bool beginFactory(const PumpCalibration& baseline,uint32_t revision,unsigned edgeRate,const Plan& plan,uint64_t runId,uint64_t now,const Policy& p,const DeliveryPermit& permit){
        if(state_!=VerifyState::Idle)return false;
        uint64_t duration=0;if(!permit.allowed()||!p.valid(baseline)||!revision||!runId||!plan.valid(p,duration)||(edgeRate!=baseline.mainsHz&&edgeRate!=2*baseline.mainsHz)){state_=VerifyState::Failed;return false;}
        if(plan.volume()){
            const auto per=PumpRegulation(baseline).perClick(float(plan.referencePressure));
            const double clicks=per.valid?std::round(plan.targetMl/double(per.value)):0;
            if(!positive(clicks)||clicks<double(p.minClicks)||clicks>double(plan.hardClicks)||clicks>=double(UINT64_MAX)){state_=VerifyState::Failed;return false;}
            targetClicks_=uint64_t(clicks);
        }
        model_={};model_.baseline=baseline;model_.revision=model_.baselineRevision=revision;model_.edgeRate=edgeRate;purpose_=VerifyPurpose::Factory;
        plan_=plan;policy_=p;runId_=runId;beganAt_=now;state_=VerifyState::AwaitRun;return true;
    }
    VerifyPurpose purpose()const{return purpose_;}
    uint64_t targetClicks()const{return targetClicks_;}
    double targetMl()const{return plan_.targetMl;}
    uint32_t previousRevision()const{return prior_.revision?prior_.revision:model_.baselineRevision;}
    double previousMl()const{return previousMl_;}
    bool matchesPolicy(const Policy& p)const{
        const auto& q=policy_;
        return p.minClicks==q.minClicks&&p.maxClicks==q.maxClicks&&p.maxRunUs==q.maxRunUs&&p.maxIntervalUs==q.maxIntervalUs&&p.maxPressureAgeUs==q.maxPressureAgeUs&&
          p.lowPressure==q.lowPressure&&p.highPressure==q.highPressure&&p.minMl==q.minMl&&p.maxMl==q.maxMl&&p.maxRelativeUncertainty==q.maxRelativeUncertainty&&
          p.minFactor==q.minFactor&&p.maxFactor==q.maxFactor&&p.minKnotSpacing==q.minKnotSpacing&&p.maxRateSpread==q.maxRateSpread&&p.maxRepeatSpread==q.maxRepeatSpread&&p.maxMeanError==q.maxMeanError&&p.maxError==q.maxError;
    }
    // Service owner only: compact aggregate review avoids repeated copies of
    // measurement and prediction records. No reference crosses owner boundary.
    const Comparison& review()const{return comparison_;}
    bool sameSchedule(const Verification& other)const{
        if(plan_.volume()||other.plan_.volume())return plan_.volume()&&other.plan_.volume()&&plan_.demand==other.plan_.demand&&plan_.knot==other.plan_.knot;
        if(plan_.count!=other.plan_.count)return false;
        for(size_t i=0;i<plan_.count;++i)if(plan_.segments[i].demand!=other.plan_.segments[i].demand||plan_.segments[i].durationUs!=other.plan_.segments[i].durationUs)return false;
        return true;
    }
    bool matchesFactory(const PumpCalibration& b,uint32_t revision,unsigned edgeRate)const{
        return purpose_==VerifyPurpose::Factory&&model_.revision==revision&&model_.edgeRate==edgeRate&&model_.baseline.mainsHz==b.mainsHz&&model_.baseline.zeroFlowPerClick==b.zeroFlowPerClick&&model_.baseline.minPressure==b.minPressure&&model_.baseline.maxPressure==b.maxPressure;
    }
    bool freeze(const Run& r,uint64_t now,const DeliveryPermit& permit){
        if(state_!=VerifyState::AwaitRun)return false;
        Summary s{};if(!permit.allowed()||r.id!=runId_||(purpose_==VerifyPurpose::NewCandidate&&r.initial.timeUs<=model_.lastTrainingEnd)||r.initial.timeUs<beganAt_||r.initial.edgeRate!=model_.edgeRate||!replay(r,model_.baseline,policy_,s,purpose_==VerifyPurpose::Factory?nullptr:&model_,plan_.volume()?nullptr:&plan_)||(!plan_.volume()&&s.maxRate<=s.minRate)||now<s.end||
          (plan_.volume()&&(r.planId!=plan_.id||r.pattern!=Pattern::Regular||s.clicks<targetClicks_||s.clicks>plan_.hardClicks||s.end-s.begin>plan_.maxUs||(purpose_!=VerifyPurpose::Factory&&std::fabs(s.meanRate-model_.knots[plan_.knot].rate)>policy_.maxRateSpread)||std::fabs(s.candidateMl-plan_.targetMl)>policy_.maxError*plan_.targetMl))){state_=VerifyState::Failed;return false;}
        previousMl_=s.legacyMl;
        if(prior_.revision){Summary previous{};if(!replay(r,model_.baseline,policy_,previous,&prior_,nullptr,true)){state_=VerifyState::Failed;return false;}previousMl_=previous.candidateMl;}
        prediction_={r.id,plan_.id,model_.revision,model_.baselineRevision,s,previousMl_*density(ReferenceC),s.candidateMl*density(ReferenceC)};frozenAt_=now;state_=VerifyState::AwaitMeasurement;return true;
    }
    bool measure(uint64_t runId,uint64_t planId,const Measurement& measurement,uint64_t now,const DeliveryPermit& permit){
        if(state_!=VerifyState::AwaitMeasurement||runId!=runId_||planId!=plan_.id)return false;
        Normalized m{};if(!permit.allowed()||now<=frozenAt_||!normalize(measurement,policy_,m)){state_=VerifyState::Failed;return false;}
        const auto s=prediction_.summary;Comparison c{};c.prediction=prediction_;c.measured=m;c.rawMeasurement=measurement;c.delivery=metrics(m,s);c.legacySignedMl=previousMl_-m.ml;c.candidateSignedMl=s.candidateMl-m.ml;
        c.legacyRelative=std::fabs(c.legacySignedMl)/m.ml;c.candidateRelative=std::fabs(c.candidateSignedMl)/m.ml;
        c.upperRelative=(std::fabs(c.candidateSignedMl)+m.uncertaintyMl)/(m.ml-m.uncertaintyMl);
        // Improvement must exceed the measurement uncertainty on both errors.
        c.accepted=finite(c.upperRelative)&&c.upperRelative<=policy_.maxError&&(purpose_!=VerifyPurpose::NewCandidate||std::fabs(c.candidateSignedMl)+2*m.uncertaintyMl<std::fabs(c.legacySignedMl));
        if(plan_.volume())c.accepted=c.accepted&&(std::fabs(m.ml-plan_.targetMl)+m.uncertaintyMl)<=policy_.maxError*plan_.targetMl;
        c.recommended=c.accepted&&c.upperRelative<=policy_.maxMeanError&&(!plan_.volume()||std::fabs(m.ml-plan_.targetMl)+m.uncertaintyMl<=policy_.maxMeanError*plan_.targetMl);
        comparison_=c;state_=VerifyState::Compared;return true;
    }
    bool matches(const Model& m)const{
        if(purpose_==VerifyPurpose::Factory||m.count>MaxKnots||m.schema!=model_.schema||m.revision!=model_.revision||m.baselineRevision!=model_.baselineRevision||m.edgeRate!=model_.edgeRate||m.count!=model_.count||m.lastTrainingId!=model_.lastTrainingId||m.lastTrainingEnd!=model_.lastTrainingEnd||m.lowPressure!=model_.lowPressure||m.highPressure!=model_.highPressure||m.baseline.mainsHz!=model_.baseline.mainsHz||m.baseline.zeroFlowPerClick!=model_.baseline.zeroFlowPerClick||m.baseline.minPressure!=model_.baseline.minPressure||m.baseline.maxPressure!=model_.baseline.maxPressure)return false;
        for(size_t i=0;i<m.count;++i){if(m.knots[i].rate!=model_.knots[i].rate||m.knots[i].factor!=model_.knots[i].factor)return false;}return true;
    }
    void cancel(){if(state_==VerifyState::AwaitRun||state_==VerifyState::AwaitMeasurement)state_=VerifyState::Failed;}
private:
    VerifyState state_=VerifyState::Idle;VerifyPurpose purpose_=VerifyPurpose::NewCandidate;Model model_{},prior_{};double previousMl_=0;Plan plan_{};Policy policy_{};uint64_t runId_=0,beganAt_=0,frozenAt_=0,targetClicks_=0;Prediction prediction_{};Comparison comparison_{};
};
// Independent chronological holdouts with distinct immutable plans. This is
// a preview decision only; not a save/apply authorization or hardware gate.
// Internal common aggregation: current-session chronology is independent of
// boot-local IDs/time saved with an older verified calibration. New candidates
// still require all holdouts to follow their training records.
inline bool reviewHoldouts(const Verification* c,size_t count,const Policy& p,VerifyPurpose purpose,uint32_t revision,uint32_t baseRevision,uint64_t lastId,uint64_t lastEnd,bool volumeImprovement=false){
    if(!c||(count!=Holdouts&&!(volumeImprovement&&count==1)))return false;
    double sum=0;
    for(size_t i=0;i<count;++i){if(c[i].state()!=VerifyState::Compared||c[i].purpose()!=purpose||!c[i].matchesPolicy(p))return false;const auto& a=c[i].review();const auto& q=a.prediction;const auto& s=q.summary;
        if((volumeImprovement&&c[i].targetMl()<=0)||!a.accepted||q.revision!=revision||q.baselineRevision!=baseRevision||q.runId!=s.id||q.runId<=lastId||s.begin<=lastEnd||s.end<=s.begin||!q.planId||!finite(a.upperRelative)||a.upperRelative<0||a.upperRelative>p.maxError)return false;
        for(size_t j=0;j<i;++j)if(q.planId==c[j].review().prediction.planId||c[i].sameSchedule(c[j]))return false;
        sum+=a.upperRelative;lastId=q.runId;lastEnd=s.end;
    }return volumeImprovement||sum/count<=p.maxMeanError;
}
inline bool acceptedHoldouts(const Model& m,const Verification* c,size_t count,const Policy& p,bool volumeImprovement=false){
    if(!m.valid(p)||!c||(count!=Holdouts&&!(volumeImprovement&&count==1)))return false;
    for(size_t i=0;i<count;++i)if(!c[i].matches(m))return false;
    return reviewHoldouts(c,count,p,VerifyPurpose::NewCandidate,m.revision,m.baselineRevision,m.lastTrainingId,m.lastTrainingEnd,volumeImprovement);
}
inline bool acceptedExistingHoldouts(const Model& m,const Verification* c,size_t count,const Policy& p){
    if(!m.valid(p)||!c||(count!=Holdouts&&!(count==1&&c[0].targetMl()>0)))return false;
    for(size_t i=0;i<count;++i)if(!c[i].matches(m))return false;
    return reviewHoldouts(c,count,p,VerifyPurpose::Existing,m.revision,m.baselineRevision,0,0,count==1);
}
inline bool acceptedFactoryHoldouts(const PumpCalibration& b,uint32_t revision,unsigned edgeRate,const Verification* c,size_t count,const Policy& p){
    if(!p.valid(b)||!revision||!c||(count!=Holdouts&&!(count==1&&c[0].targetMl()>0)))return false;
    for(size_t i=0;i<count;++i)if(!c[i].matchesFactory(b,revision,edgeRate))return false;
    return reviewHoldouts(c,count,p,VerifyPurpose::Factory,revision,revision,0,0,count==1);
}
}
