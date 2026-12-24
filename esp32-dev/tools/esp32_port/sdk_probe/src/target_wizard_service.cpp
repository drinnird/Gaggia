#include "../../target/WizardServiceMailbox.h"
using namespace gaggia::target;
using namespace gaggia::target::wizard;
extern "C" __attribute__((noinline)) unsigned gaggia_wizard_service_link_check(WizardServiceMailbox& mailbox,PumpWizardSequence& sequence,unsigned op,uint64_t now,const LocalGuards& guards,SequenceSnapshot& snapshot,const ServiceReceipt& receipt,const MeasurementEntry& entry,const MeasurementProvenance& provenance,const Policy& policy,Measurement& measurement,Normalized& normalized){
    switch(op){case 0:return mailbox.publishSnapshot(sequence);case 1:return mailbox.takeSnapshot(snapshot);case 2:return mailbox.submit(receipt);case 3:return mailbox.consume(sequence,now,guards);case 4:return validateEntry(snapshot,entry,provenance,policy,measurement,normalized);default:return 0;}
}
extern "C" __attribute__((noinline)) unsigned gaggia_wizard_review_link_check(Verification& v,unsigned op,const Model& model,const Plan& plan,const Policy& policy,const DeliveryPermit& permit,const Run& run,const Measurement& m,uint64_t now,const Verification* all){
    switch(op){case 0:return v.begin(model,plan,run.id,now,policy,permit,VerifyPurpose::Existing);case 1:return v.beginFactory(model.baseline,model.baselineRevision,model.edgeRate,plan,run.id,now,policy,permit);case 2:return v.freeze(run,now,permit);case 3:return v.measure(run.id,plan.id,m,now,permit);case 4:return acceptedExistingHoldouts(model,all,Holdouts,policy);case 5:return acceptedFactoryHoldouts(model.baseline,model.baselineRevision,model.edgeRate,all,Holdouts,policy);default:return 0;}
}
