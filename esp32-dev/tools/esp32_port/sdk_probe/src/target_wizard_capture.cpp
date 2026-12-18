#include "../../target/WizardCaptureService.h"
using namespace gaggia::target;
using namespace gaggia::target::wizard;
extern "C" __attribute__((noinline)) bool gaggia_wizard_capture_link_check(WizardCaptureService& service,unsigned op,uint32_t candidateRevision,uint64_t now,const SequencePlan& plan,const Plan& controllerPlan,const Policy& p,const PumpCalibration& b,const Model* existing,FlowEvidenceWindow* pool,size_t capacity,const DeliveryPermit& permit,const SequenceSnapshot& s,const Run& run,const MeasurementEntry& entry,const MeasurementProvenance& provenance,ServiceReceipt& receipt){
    switch(op){case 0:return service.begin(s.session,plan,p,b,candidateRevision,existing,pool,capacity,permit);case 1:return service.training(s,run,entry,provenance,permit,receipt);case 2:return service.fitCandidate(s,permit,receipt);case 3:return service.prepare(s,controllerPlan,now,permit);case 4:return service.freeze(s,run,now,permit,receipt);case 5:return service.measure(s,entry,provenance,now,permit,receipt);case 6:return service.review(s,receipt);case 7:service.cancel();return true;default:return false;}
}
