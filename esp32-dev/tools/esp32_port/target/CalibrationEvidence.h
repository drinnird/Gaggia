#pragma once
// Local fixture evidence only. No calibration value is applied to a live
// sensor, persisted, or accepted from the web. No bus access or actuator path.
#include "Acquisition.h"
#include <cstdint>
#include <cmath>
namespace gaggia::target {
struct CalibrationPermit {
    bool localAuthorized=false,exclusiveCapture=false,outputsInhibited=false;
    bool allowed()const{return localAuthorized&&exclusiveCapture&&outputsInhibited;}
};
inline bool sensorCode(RawSensorKind kind,uint32_t word,int& code,float& legacy){
    if(kind==RawSensorKind::Pressure1015){
        if(word>0xffffu)return false;
        auto d=control::pressure1015(static_cast<uint16_t>(word),true);if(!d.valid)return false;
        code=control::signedBits(word>>4,12);legacy=d.value;return true;
    }
    if(kind!=RawSensorKind::Temperature31855)return false;
    auto d=control::temperature31855(word,true);if(!d.valid)return false;
    code=control::signedBits(word>>18,14);legacy=d.value;return true;
}
struct CapturePolicy {
    RawSensorKind kind{};unsigned count=0;int minCode=0,maxCode=0,maxSpread=0;
    double minReference=0,maxReference=0;uint64_t minSpacingUs=0,maxAgeUs=0,windowUs=0;
    bool valid()const{
        if(kind!=RawSensorKind::Pressure1015&&kind!=RawSensorKind::Temperature31855)return false;
        const int rail=kind==RawSensorKind::Pressure1015?2048:8192;
        // Reject saturated rails even if the fixture accidentally requests them.
        return count>=2&&count<=64&&minCode>-rail&&maxCode<rail-1&&minCode<maxCode&&maxSpread>=0&&maxSpread<=maxCode-minCode&&
            std::isfinite(minReference)&&std::isfinite(maxReference)&&minReference<maxReference&&
            minSpacingUs&&maxAgeUs&&windowUs&&minSpacingUs<=windowUs/(count-1);
    }
};
struct CalibrationPoint {
    RawSensorKind kind{};double reference=0;unsigned count=0;int low=0,high=0;int64_t sum=0;
    uint64_t first=0,last=0;
    double mean()const{return count?double(sum)/count:0;}
};
enum class CaptureState:uint8_t {Idle,Collecting,Complete,Rejected};
class CalibrationCapture {
public:
    explicit CalibrationCapture(CapturePolicy policy):policy_(policy){}
    CaptureState state()const{return state_;}
    bool begin(uint64_t now,double reference,const CalibrationPermit& permit){
        // No silently replacing an active acquisition. A new point needs
        // explicit cancel/finish and a newly supplied reference.
        if(state_==CaptureState::Collecting)return false;
        point_={};state_=CaptureState::Rejected;
        if(!permit.allowed()||!policy_.valid()||!std::isfinite(reference)||reference<policy_.minReference||reference>policy_.maxReference)return false;
        point_.kind=policy_.kind;point_.reference=reference;started_=lastNow_=now;state_=CaptureState::Collecting;return true;
    }
    bool observe(uint64_t now,const RawSensorReceipt& r,const CalibrationPermit& permit){
        if(state_!=CaptureState::Collecting)return false;
        if(!permit.allowed()||now<lastNow_||now-started_>policy_.windowUs)return reject();
        lastNow_=now;
        const auto& sample=r.sample;int code=0;float legacy=0;
        if(r.kind!=policy_.kind||!sample.valid||sample.failure!=control::SampleFailure::None||sample.time<started_||sample.time>now||now-sample.time>policy_.maxAgeUs||
            !sensorCode(r.kind,r.word,code,legacy)||!std::isfinite(sample.value)||sample.value!=legacy||code<policy_.minCode||code>policy_.maxCode)return reject();
        if(point_.count){
            if(sample.time<=point_.last)return reject();
            // A sample arriving too early is not counted as independent evidence.
            if(sample.time-point_.last<policy_.minSpacingUs)return false;
            if(code<point_.low)point_.low=code;
            if(code>point_.high)point_.high=code;
        }else{point_.first=sample.time;point_.low=point_.high=code;}
        if(point_.high-point_.low>policy_.maxSpread)return reject();
        point_.last=sample.time;point_.sum+=code;++point_.count;
        if(point_.count==policy_.count)state_=CaptureState::Complete;
        return true;
    }
    void cancel(){point_={};state_=CaptureState::Idle;}
    bool result(CalibrationPoint& out,const CalibrationPermit& permit)const{out={};if(state_!=CaptureState::Complete||!permit.allowed())return false;out=point_;return true;}
private:
    bool reject(){point_={};state_=CaptureState::Rejected;return false;}
    const CapturePolicy policy_;CalibrationPoint point_{};CaptureState state_=CaptureState::Idle;uint64_t started_=0,lastNow_=0;
};
// All acceptance limits are supplied by a qualified local fixture. The
// result is a candidate transfer model, not a safety limit or authorization.
struct FitPolicy {
    double minReferenceSpan=0,minInteriorFraction=0,minSlope=0,maxSlope=0,maxResidual=0,maxAbsOffset=0;
    bool valid()const{return std::isfinite(minReferenceSpan)&&minReferenceSpan>0&&std::isfinite(minInteriorFraction)&&minInteriorFraction>0&&minInteriorFraction<=0.5&&std::isfinite(minSlope)&&std::isfinite(maxSlope)&&minSlope>0&&minSlope<=maxSlope&&std::isfinite(maxResidual)&&maxResidual>=0&&std::isfinite(maxAbsOffset)&&maxAbsOffset>=0;}
};
struct TimedCalibrationReceipt {RawSensorReceipt raw{};uint64_t receivedAt=0;};
struct CalibrationReference {double value=0;uint64_t begunAt=0;};
enum class FitStatus:uint8_t {Denied,InvalidEvidence,ReferenceSpacing,Slope,Offset,Residual,AcceptedPreview};
struct CalibrationPreview {
    FitStatus status=FitStatus::Denied;double countsPerUnit=0,zeroCode=0,temperatureOffset=0;
    double legacyError[3]{},correctedError[3]{};
};
inline bool validPoint(const CalibrationPoint& p,const CapturePolicy& policy){
    return p.kind==policy.kind&&p.count==policy.count&&std::isfinite(p.reference)&&p.reference>=policy.minReference&&p.reference<=policy.maxReference&&
        p.low>=policy.minCode&&p.high<=policy.maxCode&&p.high>=p.low&&p.high-p.low<=policy.maxSpread&&p.sum>=int64_t(p.low)*(p.count-1)+p.high&&p.sum<=int64_t(p.high)*(p.count-1)+p.low&&
        p.last>=p.first&&p.last-p.first<=policy.windowUs&&p.last-p.first>=policy.minSpacingUs*(p.count-1);
}
// Low and high references define the candidate; the middle reference is
// independent validation evidence. Ordered, non-overlapping capture windows.
inline CalibrationPreview previewCalibration(const CalibrationPoint (&p)[3],const CapturePolicy& capture,const FitPolicy& fit,const CalibrationPermit& permit){
    if(!permit.allowed())return {};
    CalibrationPreview r;r.status=FitStatus::InvalidEvidence;
    if(!capture.valid()||!fit.valid())return r;
    for(const auto& point:p)if(!validPoint(point,capture))return r;
    if(p[0].last>=p[1].first||p[1].last>=p[2].first)return r;
    const double span=p[2].reference-p[0].reference;
    r.status=FitStatus::ReferenceSpacing;
    if(!std::isfinite(span)||span<fit.minReferenceSpan||p[1].reference<=p[0].reference||p[1].reference>=p[2].reference||
        (p[1].reference-p[0].reference)/span<fit.minInteriorFraction||(p[2].reference-p[1].reference)/span<fit.minInteriorFraction)return r;
    const double slope=(p[2].mean()-p[0].mean())/span;
    r.status=FitStatus::Slope;
    if(!std::isfinite(slope)||slope<fit.minSlope||slope>fit.maxSlope)return r;
    CalibrationPreview candidate;candidate.countsPerUnit=slope;
    if(capture.kind==RawSensorKind::Pressure1015){
        candidate.zeroCode=p[0].mean()-slope*p[0].reference;
        r.status=FitStatus::Offset;
        if(!std::isfinite(candidate.zeroCode)||std::fabs(candidate.zeroCode-control::Pressure1015NominalZero)>fit.maxAbsOffset)return r;
    }else{
        // Preserve the MAX31855's fixed quarter-degree conversion; report
        // only an additive correction, not an arbitrary thermocouple gain.
        candidate.countsPerUnit=4;
        candidate.temperatureOffset=((p[0].reference-p[0].mean()*0.25)+(p[2].reference-p[2].mean()*0.25))*0.5;
        r.status=FitStatus::Offset;
        if(!std::isfinite(candidate.temperatureOffset)||std::fabs(candidate.temperatureOffset)>fit.maxAbsOffset)return r;
    }
    r.status=FitStatus::Residual;
    for(unsigned i=0;i<3;++i){
        const double raw=p[i].mean();const bool pressure=capture.kind==RawSensorKind::Pressure1015;
        const double legacy=pressure?(raw-control::Pressure1015NominalZero)/double(control::Pressure1015NominalCountsPerBar):raw*0.25;
        const double corrected=pressure?(raw-candidate.zeroCode)/slope:raw*0.25+candidate.temperatureOffset;
        candidate.legacyError[i]=legacy-p[i].reference;candidate.correctedError[i]=corrected-p[i].reference;
        if(!std::isfinite(candidate.legacyError[i])||!std::isfinite(candidate.correctedError[i])||std::fabs(candidate.correctedError[i])>fit.maxResidual)return r;
        // Qualify the worst observed sample too; an acceptable mean must
        // not mask an excessive individual deviation.
        for(int code:{p[i].low,p[i].high}){
            const double value=pressure?(code-candidate.zeroCode)/slope:code*0.25+candidate.temperatureOffset;
            if(!std::isfinite(value)||std::fabs(value-p[i].reference)>fit.maxResidual)return r;
        }
    }
    candidate.status=FitStatus::AcceptedPreview;return candidate;
}
} // namespace
