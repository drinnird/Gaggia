// Inert compile-only link anchor. Evidence is already collected by a trusted
// fixture; the replay performs no live acquisition, actuation or flash writes.
#include "../../target/DeliveryCalibration.h"
extern "C" __attribute__((noinline)) unsigned gaggia_delivery_calibration_link_check(
    bool weight,const gaggia::target::DeliveryPermit& permit,
    const gaggia::target::PumpCalibration& baseline,const gaggia::target::FlowPreviewPolicy& flowPolicy,
    const gaggia::target::WeightPreviewPolicy& weightPolicy,const gaggia::target::FlowEvidenceRun* flow,
    const gaggia::target::WeightEvidenceRun* mass,std::size_t count,gaggia::target::DeliveryPreview& out){
    using namespace gaggia::target;
    out=weight?previewPredictiveWeight(mass,count,weightPolicy,permit):previewFlowDelivery(flow,count,baseline,flowPolicy,permit);
    return unsigned(out.status);
}
