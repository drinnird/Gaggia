// Inert compile/link anchor. Never called by setup/loop. No GPIO or mounting.
#include "../../target/PumpCalibrationRegistry.h"
#include "../../target/PatternCalibrationPreview.h"
#include "../../target/ProfileSlotIo.h"
using namespace gaggia::target;
using namespace gaggia::target::wizard;
extern "C" __attribute__((noinline)) unsigned gaggia_calibration_lifecycle_link_check(PumpCalibrationRegistry& r,PumpCalibrationJournal& j,const WizardCaptureService& s,unsigned op,uint32_t expected,uint32_t rev,const ReviewPermit& review,const BootStoragePermit& boot,const MaintenanceStoragePermit& storage,const Run& run,Summary& result,const PatternPair (&pairs)[4],const Model& m,const Policy& p,const DeliveryPermit& delivery,PatternPreview& pattern){
    ProfileSlotIo io("/littlefs/gpc-a","/littlefs/gpc-b");
    switch(op){case 0:return r.stage(expected,s,review);case 1:return r.changeDurably(j,io,CalibrationChange::Approve,expected,rev,review,storage)==JournalResult::Ok;case 2:return r.changeDurably(j,io,CalibrationChange::Rollback,expected,0,review,storage)==JournalResult::Ok;case 3:return r.changeDurably(j,io,CalibrationChange::Factory,expected,0,review,storage)==JournalResult::Ok;case 4:return unsigned(j.boot(io,r,boot));case 5:return unsigned(j.commit(io,r,storage));case 6:return r.observe(run,result);case 7:return previewPattern(pairs,m,p,delivery,1.1,2.,pattern);case 8:return r.discard(expected,rev,review);default:return 0;}
}

#include "../../target/WizardUiApi.h"
extern "C" __attribute__((noinline)) ProfileApiReply gaggia_wizard_ui_link_check(WizardUiApi& api,WizardUiBridge* bridge,const ProfileApiRequest& req,const VerifiedAccess& access,uint64_t now,char* out,size_t cap){api.bind(bridge);api.poll();return api.handle(req,access,now,out,cap);}
