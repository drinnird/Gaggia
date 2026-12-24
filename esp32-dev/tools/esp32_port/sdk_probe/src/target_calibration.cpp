// Compile-only calibration evidence candidate. No setup/loop invocation,
// hardware writes, sensor acquisition, persistent state, or remote route.
#include "../../target/CalibrationEvidence.h"
#include <cstddef>
extern "C" __attribute__((noinline)) unsigned gaggia_calibration_link_check(
    const gaggia::target::CapturePolicy& capture,const gaggia::target::FitPolicy& fit,
    const gaggia::target::CalibrationPermit& permit,const gaggia::target::TimedCalibrationReceipt* receipts,std::size_t receiptCount,
    const gaggia::target::CalibrationReference (&reference)[3],gaggia::target::CalibrationPreview& out){
    using namespace gaggia::target;
    out={};if(!permit.allowed()||!capture.valid()||!fit.valid()||!receipts||receiptCount!=3u*capture.count)return unsigned(FitStatus::Denied);
    // The trusted fixture supplies exactly 3 * capture.count completed receipts.
    CalibrationCapture point(capture);CalibrationPoint evidence[3]{};
    out.status=FitStatus::InvalidEvidence;
    for(unsigned i=0;i<3;++i){
        const auto* group=receipts+i*capture.count;
        if(!point.begin(reference[i].begunAt,reference[i].value,permit))return unsigned(FitStatus::InvalidEvidence);
        for(unsigned j=0;j<capture.count;++j)if(!point.observe(group[j].receivedAt,group[j].raw,permit))return unsigned(FitStatus::InvalidEvidence);
        if(!point.result(evidence[i],permit))return unsigned(FitStatus::InvalidEvidence);
    }
    out=previewCalibration(evidence,capture,fit,permit);return unsigned(out.status);
}
