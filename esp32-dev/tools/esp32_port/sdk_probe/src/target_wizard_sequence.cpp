// Inert compile anchor, no machine integration or actuator authority.
#include "../../target/PumpWizardSequence.h"
extern "C" __attribute__((noinline)) unsigned gaggia_wizard_sequence_link_check(
    gaggia::target::wizard::PumpWizardSequence& sequence,unsigned op,uint64_t session,uint64_t ticket,uint64_t now,
    const gaggia::target::wizard::SequencePlan& plan,const gaggia::target::wizard::Policy& policy,const gaggia::target::PumpCalibration& baseline,
    const gaggia::target::wizard::LocalGuards& guards,const gaggia::target::CountSnapshot& count,bool trustedReceipt,uint32_t revision,uint64_t planId,
    const gaggia::target::wizard::Measurement& measurement,gaggia::target::wizard::Normalized& normalized,gaggia::target::wizard::SequenceSnapshot& out){
    using namespace gaggia::target::wizard;
    switch(op){
    case 0:return sequence.begin(plan,policy,baseline,session,now,guards);
    case 1:return sequence.authorize(session,ticket,trustedReceipt,now,count,guards);
    case 2:return sequence.tick(now,count,guards);
    case 3:return sequence.fitReceipt(session,ticket,revision,trustedReceipt,now,guards);
    case 4:return sequence.predictionReceipt(session,ticket,planId,revision,trustedReceipt,now,guards);
    case 5:return sequence.measurementReceipt(session,ticket,trustedReceipt,now,guards);
    case 6:return sequence.reviewReceipt(session,ticket,trustedReceipt,now,guards);
    case 7:sequence.cancel();return 1;
    case 8:out=sequence.snapshot();return 1;
    case 9:return normalizeStageMeasurement(sequence.snapshot(),session,ticket,measurement,policy,normalized);
    default:return 0;
    }
}
