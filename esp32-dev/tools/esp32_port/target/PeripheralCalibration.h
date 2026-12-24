#pragma once
// Local acquisition-only calibration workflow. References and fit acceptance
// bounds come from the independent fixture operator, never from the machine.
// No calibrated value is applied to controller inputs or persisted here.
#include "SensorDiagnostics.h"
#include <optional>
#include <cstdlib>
#include <cerrno>
namespace gaggia::target {
// One-point pressure tare never estimates sensitivity. Factory limits reuse the
// existing 0.5 bar depressurized window and 0.05 bar stability requirement;
// the absolute offset bound prevents accumulating corrections over repeated tares.
struct PressureTareLimits {
    double minSlope=0,maxSlope=0,maxResidual=0,maxAbsOffset=0;
    bool valid()const{return std::isfinite(minSlope)&&std::isfinite(maxSlope)&&minSlope>0&&minSlope<=maxSlope&&std::isfinite(maxResidual)&&maxResidual>=0&&std::isfinite(maxAbsOffset)&&maxAbsOffset>=0;}
    bool accepts(double slope,double zero)const{return valid()&&std::isfinite(slope)&&slope>=minSlope&&slope<=maxSlope&&std::isfinite(zero)&&std::fabs(zero-control::Pressure1015NominalZero)<=maxAbsOffset;}
    static PressureTareLimits fromFit(const FitPolicy& p){return p.valid()?PressureTareLimits{p.minSlope,p.maxSlope,p.maxResidual,p.maxAbsOffset}:PressureTareLimits{};}
    static PressureTareLimits factory(){const double slope=control::Pressure1015NominalCountsPerBar;return {slope,slope,.05,slope*.5};}
};
class PeripheralCalibration {
public:
    static constexpr uint64_t Window=10000000;
    bool reset(RawSensorKind kind){
        if(active())return false;
        kind_=kind;count_=0;capture_.reset();selected_=true;return true;
    }
    bool active()const{return capture_&&capture_->state()==CaptureState::Collecting;}
    bool selected()const{return selected_;}
    RawSensorKind kind()const{return kind_;}
    unsigned count()const{return count_;}
    const CalibrationPoint& point(unsigned n)const{return points_[n];}
    void cancel(){if(capture_)capture_->cancel();}
    bool begin(uint64_t now,double ref,uint64_t lastSequence,bool allowed){
        if(!selected_||active()||count_>=3||!allowed||!std::isfinite(ref))return false;
        if(count_&&(ref<=points_[count_-1].reference||now<=points_[count_-1].last))return false;
        const auto policy=capturePolicy();capture_.emplace(policy);
        start_=now;seen_=lastSequence;return capture_->begin(now,ref,permit(allowed));
    }
    enum class Update { None, Complete, Rejected };
    Update poll(uint64_t now,const SamplePublication& latest,const SensorDiagnostic& d,bool allowed){
        if(!active())return Update::None;
        if(!allowed||now<start_||now-start_>Window){cancel();return Update::Rejected;}
        if(!latest.sequence||latest.sequence==seen_)return Update::None;
        if(latest.sequence<seen_){cancel();return Update::Rejected;}
        // The independent diagnostic mailbox can lag a publication by one task
        // step. Do not count or reject it until both identify the same sample.
        if(d.publication.sequence!=latest.sequence)return Update::None;
        seen_=latest.sequence;
        if(latest.sample.time<start_)return Update::None;
        const auto p=capturePolicy();
        if(!diagnosticUsable(d,kind_,now,p.maxAgeUs)||latest.sample.time!=d.publication.sample.time||latest.sample.value!=d.publication.sample.value||!latest.sample.valid){cancel();return Update::Rejected;}
        capture_->observe(now,d.receipt,permit(allowed));
        if(capture_->state()==CaptureState::Rejected)return Update::Rejected;
        if(capture_->state()!=CaptureState::Complete)return Update::None;
        CalibrationPoint result{};if(!capture_->result(result,permit(allowed))){cancel();return Update::Rejected;}
        points_[count_++]=result;return Update::Complete;
    }
    CalibrationPreview fit(const FitPolicy& policy,bool allowed)const{
        if(!selected_||active()||count_!=3||!allowed)return {};
        return previewCalibration(points_,capturePolicy(),policy,permit(allowed));
    }
    // Routine tare preserves independently commissioned sensitivity. Reject
    // a large change or unstable sample set rather than masking pressure.
    CalibrationPreview tare(const FitPolicy& policy,double slope,double previousZero,bool allowed)const{return tare(PressureTareLimits::fromFit(policy),slope,previousZero,allowed);}
    CalibrationPreview tare(const PressureTareLimits& policy,double slope,double previousZero,bool allowed)const{
        CalibrationPreview r;
        if(!allowed||!selected_||active()||count_!=1||kind_!=RawSensorKind::Pressure1015)return r;
        const auto& p=points_[0];r.status=FitStatus::InvalidEvidence;
        if(!policy.valid()||!validPoint(p,capturePolicy())||p.reference!=0)return r;
        r.status=FitStatus::Slope;if(!std::isfinite(slope)||slope<policy.minSlope||slope>policy.maxSlope)return r;
        const auto zero=p.mean();r.status=FitStatus::Offset;
        if(!std::isfinite(previousZero)||std::fabs(zero-control::Pressure1015NominalZero)>policy.maxAbsOffset||std::fabs(zero-previousZero)>slope*.5)return r;
        r.status=FitStatus::Residual;
        const double limit=std::min(policy.maxResidual,.05);
        if(std::max(std::fabs(p.low-zero),std::fabs(p.high-zero))/slope>limit||std::max(std::fabs(p.low-previousZero),std::fabs(p.high-previousZero))/slope>.5)return r;
        r.countsPerUnit=slope;r.zeroCode=zero;r.legacyError[0]=(zero-previousZero)/slope;r.status=FitStatus::AcceptedPreview;return r;
    }
private:
    static CalibrationPermit permit(bool allowed){return {allowed,allowed,allowed};}
    CapturePolicy capturePolicy()const{
        // Broad collection bounds only. Actual acceptance is controlled by
        // the explicit independent FitPolicy, including worst-sample residual.
        const bool pressure=kind_==RawSensorKind::Pressure1015;
        return {kind_,16,pressure?-2047:-8191,pressure?2046:8190,pressure?4093:16381,
                pressure?-20.0:-2048.0,pressure?20.0:2047.5,
                pressure?10000u:70000u,pressure?30000u:150000u,Window};
    }
    RawSensorKind kind_=RawSensorKind::Pressure1015;bool selected_=false;unsigned count_=0;
    CalibrationPoint points_[3]{};std::optional<CalibrationCapture> capture_;
    uint64_t start_=0,seen_=0;
};
// Strict bounded ASCII decimal input; no NaN, infinity, exponent or whitespace.
inline bool calibrationDecimal(std::string_view s,double& value){
    if(s.empty()||s.size()>24)return false;
    bool digit=false,dot=false;size_t i=s.front()=='-'?1:0;
    for(;i<s.size();++i){char c=s[i];if(c>='0'&&c<='9')digit=true;else if(c=='.'&&!dot)dot=true;else return false;}
    if(!digit)return false;
    char b[25]{};std::memcpy(b,s.data(),s.size());char* end=nullptr;errno=0;const double v=std::strtod(b,&end);
    if(errno||end!=b+s.size()||!std::isfinite(v))return false;
    value=v;return true;
}
inline bool calibrationFitFields(std::string_view s,FitPolicy& p){
    double v[6]{};for(unsigned i=0;i<6;++i){auto pos=s.find(' ');if((i==5)!=(pos==s.npos)||!calibrationDecimal(s.substr(0,pos),v[i]))return false;if(i<5)s.remove_prefix(pos+1);}
    p={v[0],v[1],v[2],v[3],v[4],v[5]};return p.valid();
}
}
