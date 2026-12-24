// Never invoked by setup/loop. Retains the shadow preparation barrier only.
#include "../../target/WizardServiceCoordinator.h"
#include "../../target/PumpMaintenanceSession.h"
namespace gaggia::target { wizard::WizardUiApi& localCalibrationApiForService(); }
namespace gaggia::target::wizard {
// Future trusted service owner supplies capture, mailbox and immutable run storage.
WizardServiceCoordinator makeLocalCalibrationCoordinator(WizardCaptureService& service,WizardServiceMailbox& box,WizardRuntimeHandoff& join){return WizardServiceCoordinator(service,box,join,localCalibrationApiForService(),250000);}
}
extern "C" __attribute__((noinline)) unsigned gaggia_wizard_runtime_link_check(gaggia::target::wizard::WizardRuntimeHandoff& join,gaggia::target::wizard::PumpWizardSequence& sequence,gaggia::target::wizard::WizardCaptureService& service,unsigned op,uint64_t now,const gaggia::target::DeliveryPermit& permit,uint64_t session,uint64_t ticket,bool localReady,const gaggia::target::CountSnapshot& count,const gaggia::target::wizard::LocalGuards& guards){
    if(op==0)return join.offer(sequence);
    if(op==1)return join.prepare(service,now,permit);
    if(op==2)return join.authorize(sequence,session,ticket,localReady,now,count,guards);
    return 0;
}
