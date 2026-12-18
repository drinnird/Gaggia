// Inert target anchor, replay only. Never called by setup or loop.
#include "../../target/PumpWizardEvidence.h"
extern "C" __attribute__((noinline)) unsigned gaggia_pump_wizard_evidence_link_check(
    const gaggia::target::wizard::Training* runs,size_t count,size_t knots,const gaggia::target::PumpCalibration& baseline,
    uint32_t baseRevision,uint32_t revision,const gaggia::target::wizard::Policy& policy,const gaggia::target::DeliveryPermit& permit,
    gaggia::target::wizard::Fit& result,gaggia::target::wizard::Verification* verification,unsigned op,uint64_t now,
    const gaggia::target::wizard::Plan& plan,const gaggia::target::wizard::Run& run,const gaggia::target::wizard::Measurement& measurement){
    using namespace gaggia::target::wizard;
    if(op==0)return fit(runs,count,knots,baseline,baseRevision,revision,policy,permit,result);
    if(!verification)return 0;
    if(op==1)return verification->begin(result.model,plan,run.id,now,policy,permit);
    if(op==2)return verification->freeze(run,now,permit);
    if(op==3)return verification->measure(run.id,plan.id,measurement,now,permit);
    if(op==4){verification->cancel();return 1;}
    return 0;
}
