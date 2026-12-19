// Compile-only native recipe repository. No storage mount, network, task
// launch or physical outputs. The probe never calls this anchor.
#include "../../target/ProfileLibrary.h"
#include "../../target/ProfileSelection.h"
#include "../../target/ProfileCatalog.h"
#include "../../target/MachineShadow.h"
#include "../../target/ProfileSlotIo.h"
#include "../../target/MachineSettingsApi.h"
#include "../../target/PersistenceOwner.h"
#include <LittleFS.h>
namespace {
using namespace gaggia::target;
constexpr PhaseLimits limits{12,12,100,200,180000,85,98};
ProfileLibrary bank(limits);
ProfileSelection selection;
BrewSettingsMailbox settingsMailbox;
MachineSettingsApi settingsApi(settingsMailbox);
ProfileJournal journal;
ProfileSlotIo slots("/littlefs/gaggia-a.bin","/littlefs/gaggia-b.bin");
BrewSettingsJournal settingsJournal;
ProfileSlotIo settingSlots("/littlefs/settings-a.bin","/littlefs/settings-b.bin");
PersistenceOwner persistence(journal,settingsJournal);
}
namespace gaggia::target {
// Trusted service-owner endpoints only; external authentication not installed.
uint32_t profileCatalogGeneration(){return bank.generation();}
ProfileResult readProfileCatalog(uint32_t generation,size_t offset,CatalogPage& out){return catalogPage(bank,generation,offset,out);}
ProfileResult readProfileDetail(uint32_t generation,uint32_t id,uint32_t revision,ProfileRecord& out){return profileDetail(bank,generation,id,revision,out);}

ProfileResult submitRecipeSelection(uint32_t generation,uint32_t id,uint32_t revision,uint32_t& ticket){return selection.submit(bank,generation,id,revision,ticket);}
ProfileResult submitManualSelection(float flow,float restriction,uint32_t& ticket){return selection.submitManual(flow,restriction,ticket);}
bool takeSelectionReceipt(SelectionReceipt& receipt){return selection.take(receipt);}
RecipeIdentity consumeProfileSelection(MachineShadow& machine,const MachineInput& input){selection.consume(machine,input);settingsMailbox.consume(machine,input);return selection.selected();}
}
extern "C" __attribute__((noinline)) unsigned gaggia_selection_link_check(uint32_t generation,uint32_t id,uint32_t revision,bool manual){
    uint32_t ticket=0;SelectionReceipt receipt{};CatalogPage page{};ProfileRecord detail{};
    const auto r=manual?gaggia::target::submitManualSelection(2,0,ticket):gaggia::target::submitRecipeSelection(generation,id,revision,ticket);
    return unsigned(r)+unsigned(gaggia::target::takeSelectionReceipt(receipt))+unsigned(gaggia::target::readProfileCatalog(generation,0,page))+unsigned(gaggia::target::readProfileDetail(generation,id,revision,detail))+unsigned(gaggia::target::profileCatalogGeneration());
}
// Inert trusted maintenance fixture. No automatic idle/remote flash requests.
// Caller must hold actual hardware exclusion, not a browser-controlled flag.
extern "C" __attribute__((noinline)) unsigned gaggia_storage_link_check(bool boot,MachineSettings& config,const BootStoragePermit& bootPermit,const MaintenanceStoragePermit& writePermit,PersistenceResult& result){
    if(boot){
        if(!bootPermit.allowed()){result={JournalResult::Busy,JournalResult::Busy};return 0;}
        if(journal.ready()||settingsJournal.ready()){result={JournalResult::Busy,JournalResult::Busy};return 0;}
        if(!LittleFS.begin(false)){result={JournalResult::Unavailable,JournalResult::Unavailable};return 0;}
        result=persistence.boot(slots,settingSlots,bank,config,bootPermit);
    }else result=persistence.commit(slots,settingSlots,bank,settingsMailbox.snapshot(),config,writePermit);
    return 1;
}
extern "C" __attribute__((noinline)) unsigned gaggia_library_link_check(){
    using namespace gaggia::target;
    ProfileName name{};Program p{};p.count=1;p.phases[0].end=2;p.phases[0].stop.timeMs=1000;
    uint32_t id=0;
    // Separate fixture never invoked by setup/loop, no storage access here.
    if(!name.assign("Fixture",7)||bank.create(bank.generation(),name,p,id)!=ProfileResult::Ok)return 0;
    if(bank.setFavorite(bank.generation(),0,id)!=ProfileResult::Ok)return 0;
    const MachineSettings cfg{{1,170,-.2f,12,150000,30000,20000,20000,180000000},{60,.27f,-.2f,12},50000,120000,{12,12,100,200,180000,85,98},{93,140,11,2,3,100,2,4,true,true,900000000},{3000000,8000000,1000000,85,4},50000};
    MachineShadow machine(cfg);
    const auto selected=bank.select(id,1,machine);
    return unsigned(selected)+unsigned(bank.count());
}

// Compile-only interchange endpoint. Caller-owned input/output buffers;
// preview, explicit insertion and selection are separate operations. No HTTP
// route, no network authority and no GPIO access. Never invoked by probe.
#include "../../target/NativeProfileJson.h"
extern "C" __attribute__((noinline)) unsigned gaggia_native_json_link_check(const char* input,size_t length,char* output,size_t capacity,uint32_t expected,uint32_t id,uint32_t revision,bool insert){
    using namespace gaggia::target;
    NativeRecipe recipe{};
    if(!input){
        if(insert)return unsigned(NativeJsonResult::Invalid);
        ProfileRecord detail{};const auto result=readProfileDetail(expected,id,revision,detail);
        if(result!=ProfileResult::Ok)return unsigned(result);
        recipe={detail.name,detail.program};
    }else{
        const auto decoded=NativeProfileJson::decode(input,length,limits,recipe);
        if(decoded!=NativeJsonResult::Ok)return unsigned(decoded);
    }
    size_t written=0;const auto encoded=NativeProfileJson::encode(recipe,limits,output,capacity,written);
    if(encoded!=NativeJsonResult::Ok)return unsigned(encoded);
    uint32_t newId=0;
    if(insert)return unsigned(insertNativeRecipe(bank,expected,recipe,newId));
    return unsigned(written);
}
// Native editor endpoint candidate. Transport/authentication is not present.
// No remote start, selection, GPIO, or flash-write authority in this API.
#include "../../target/ProfileEditor.h"
extern "C" __attribute__((noinline)) unsigned gaggia_profile_editor_link_check(unsigned operation,uint32_t generation,uint32_t id,uint32_t revision,size_t slot,const char* input,size_t length,char* output,size_t capacity,size_t& written,gaggia::target::EditReceipt& receipt){
    using namespace gaggia::target;
    ProfileEditor editor(bank,limits);written=0;
    switch(operation){
    case 0:receipt=editor.create(generation,input,length);break;
    case 1:receipt=editor.replace(generation,id,revision,input,length);break;
    case 2:receipt=editor.erase(generation,id,revision);break;
    case 3:receipt=editor.favorite(generation,slot,id);break;
    case 4:receipt=editor.exportRecipe(generation,id,revision,output,capacity,written);break;
    default:receipt={EditStatus::Invalid,bank.generation(),0,0};break;
    }
    return unsigned(receipt.status);
}
#include "../../target/ProfileApi.h"
#include "../../target/HmiSelectionBridge.h"
#include <esp_timer.h>
namespace {
// Compile-only policy fixture. Not production request limits or authentication.
gaggia::target::ProfileApi profileApi(bank,selection,limits,{20,1000000});
gaggia::target::HmiSelectionBridge hmiSelection;
}
extern "C" __attribute__((noinline)) unsigned gaggia_profile_api_link_check(const gaggia::target::ProfileApiRequest& req,const gaggia::target::VerifiedAccess& access,uint64_t now,char* output,size_t capacity,size_t& written){
    profileApi.pollSelection();const auto result=profileApi.handle(req,access,now,output,capacity);written=result.length;return result.status;
}
// Compile-only authenticated header-to-profile path. No listener, credentials,
// entropy source, certificate or session provisioning is installed. The probe
// never calls this anchor. The external adapter must supply trusted TLS and
// verified credential issuance, never a request-controlled boolean.
#include "../../target/WebHeaders.h"
namespace gaggia::target {bool peekTelemetry(LiveTelemetry&);bool readShotSummary(TraceSummary&);TraceRead readShotPage(uint64_t,uint64_t,TracePage&);bool readAdaptiveRuntimeReport(AdaptiveRuntimeReport&);TaskHealthSnapshot shadowTaskHealth();LaunchState shadowLaunchState();EnrollmentStatus readOperationalEnrollmentStatus();}
namespace {
gaggia::target::WebSessions webSessions({"gaggia.local","https://gaggia.local",900000000,28800000000ULL,1000000,10});
bool readRuntimeStatus(gaggia::target::OperationalStatus& out){out={gaggia::target::shadowLaunchState(),gaggia::target::shadowTaskHealth(),gaggia::target::readOperationalEnrollmentStatus(),persistence.status(bank,settingsMailbox.snapshot())};return true;}
gaggia::target::MonitorApi monitorApi({gaggia::target::peekTelemetry,gaggia::target::readShotSummary,gaggia::target::readShotPage,gaggia::target::readAdaptiveRuntimeReport,readRuntimeStatus});
// Screening envelope from WP26 fixture, not hardware safety limits.
gaggia::target::CommunityPreviewApi communityApi({80000,100000,12000,8000,180000,200000,100000,30000,5000});
gaggia::target::wizard::WizardUiApi calibrationApi;
gaggia::target::AuthenticatedProfileApi authenticatedApi(webSessions,profileApi,&monitorApi,&communityApi,&settingsApi,&calibrationApi);
gaggia::target::HeaderAuthenticatedProfileApi headerApi(authenticatedApi);
}
extern "C" __attribute__((noinline)) unsigned gaggia_web_session_link_check(unsigned operation,uint64_t now,bool trustedWrite,gaggia::target::WebEntropy entropy,void* context,gaggia::target::WebCredentials& credentials,bool verifiedTls,const gaggia::target::WebHeader* headers,size_t count,gaggia::target::ApiMethod method,std::string_view path,std::string_view body,char* output,size_t capacity,size_t& written){
    written=0;
    if(operation==1)return webSessions.issueAfterAuthentication(now,trustedWrite,entropy,context,credentials)?201:503;
    if(operation==2){webSessions.revokeAll();return 204;}
    if(operation==3)return webSessions.revoke(credentials.session.view())?204:404;
    if(operation!=0)return 400;
    profileApi.pollSelection();const auto result=headerApi.handle(verifiedTls,headers,count,method,path,body,now,output,capacity);written=result.length;return result.status;
}

// Trusted local-auth adapter only; not an HTTP-accessible issuance route.
namespace gaggia::target { HmiSelectionBridge& localHmiSelection(){return hmiSelection;} wizard::WizardUiApi& localCalibrationApiForService(){return calibrationApi;} void bindCalibrationUiForLocalService(wizard::WizardUiBridge* bridge){calibrationApi.bind(bridge);} void pollProfileService(){profileApi.pollSelection();hmiSelection.poll(static_cast<uint64_t>(esp_timer_get_time()),profileApi,bank.generation(),persistence.status(bank,settingsMailbox.snapshot()));settingsApi.poll();calibrationApi.poll();} WebSessions& profileWebSessionsForLocalAuth(){return webSessions;} HeaderAuthenticatedProfileApi& profileHeadersForTransport(){return headerApi;} }
