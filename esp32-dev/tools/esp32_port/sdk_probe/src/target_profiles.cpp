// Compile-only native recipe repository. No storage mount, network, task
// launch or physical outputs. The probe never calls this anchor.
#include "../../target/ProfileLibrary.h"
#include "../../target/FactoryProfiles.h"
#include "../../target/ProfileSelection.h"
#include "../../target/ProfileCatalog.h"
#include "../../target/MachineShadow.h"
#include "../../target/ProfileSlotIo.h"
#include "../../target/MachineSettingsApi.h"
#include "../../target/ThermalPreferenceApi.h"
#include "../../target/BrewingPreferenceApi.h"
#include "../../target/PersistenceOwner.h"
#include "../../target/DeliveryCalibrationJournal.h"
#include "../../target/LiveDeliveryCapture.h"
#include "../../target/RuntimeStorageHandoff.h"
#include "../../target/EnrollmentTransaction.h"
#include "../../target/LiveTelemetry.h"
#include "../../target/StopPreferenceService.h"
#include "../../target/DisplayPreferenceService.h"
#include "../../target/MachineNameService.h"
#include "../../target/SensorDiagnostics.h"
#include "../../isolated_web/src/NetworkClock.h"
#include "../../isolated_web/src/ScanSession.h"
namespace gaggia::target {WifiSaveState operationalWifiSaveState();bool requestOperationalWifiSave(uint64_t,bool);bool operationalWifiStoragePending();JournalResult flushOperationalWifiSave(const MaintenanceStoragePermit&);void cancelOperationalWifiSave();bool peekTelemetry(LiveTelemetry&);const webbench::ScanSession& operationalWifiScan();bool operationalWifiReady();bool operationalWifiDetails(char (&)[65],char (&)[16],int&);bool startOperationalWifiScan(uint64_t);webbench::ClockReading readOperationalClock(uint64_t);bool readPressureDiagnostic(SensorDiagnostic&);bool readTemperatureDiagnostic(SensorDiagnostic&);bool peekPressure(SamplePublication&);bool peekTemperature(SamplePublication&);}
#include <LittleFS.h>
#include <esp_system.h>
#include "runtime_calibration_service.h"
#include "legacy_startup_defaults.h"
namespace gaggia::target {PressureLiveUpdate& operationalPressureUpdates();}
#include "../../target/OperationalPumpService.h"
namespace {
using namespace gaggia::target;
PhaseLimits limits=FactoryInterfacePhaseLimits;
ProfileLibrary bank(limits,NativeFactoryProfiles,NativeFactoryCount);
bool configureProfileServices(PhaseLimits reviewed);
ProfileSelection selection;
BrewSettingsMailbox settingsMailbox;
MachineSettingsApi settingsApi(settingsMailbox);
ThermalPreferenceMailbox thermalMailbox;
ThermalPreferenceJournal thermalJournal;
ProfileSlotIo thermalSlots("/littlefs/thermal-a.bin","/littlefs/thermal-b.bin");
ThermalPreferenceApi thermalApi(thermalMailbox,thermalJournal);
ProfileRecord bootProfile{};
BrewingPreferenceJournal brewingJournal;
ProfileSlotIo brewingSlots("/littlefs/brewing-a.bin","/littlefs/brewing-b.bin");
BrewingPreferenceService brewingPreferences(brewingJournal);
ProfileJournal journal;
ProfileSlotIo slots("/littlefs/gaggia-a.bin","/littlefs/gaggia-b.bin");
BrewSettingsJournal settingsJournal;
ProfileSlotIo settingSlots("/littlefs/settings-a.bin","/littlefs/settings-b.bin");
PersistenceOwner persistence(journal,settingsJournal);
RuntimeStorageHandoff storageHandoff;
LiveDeliveryCapture deliveryCapture;
RuntimeCalibrationService runtimeCalibration;
std::unique_ptr<wizard::OperationalPumpService> operationalPump;
ProfileSlotIo automatedPumpSlots("/littlefs/pump-wizard-a.bin","/littlefs/pump-wizard-b.bin");
HmiSlot<PumpDeliveryCurve> pumpCurveHandoff;
bool wizardStorage=false;
bool pumpAvailable(){return !runtimeCalibration.pending()&&deliveryCapture.state()!=LiveDeliveryCapture::State::Recording&&(storageHandoff.state()==StorageHandoffState::Idle||wizardStorage);}

ProfileSlotIo runtimeDeliverySlots("/littlefs/delivery-a.bin","/littlefs/delivery-b.bin");
// Boot correlation only, not an authorization token. Generated on first capture request.
char deliveryBootId[17]{};
void ensureCalibrationBootId(){if(!deliveryBootId[0]){uint32_t words[2]{};esp_fill_random(words,sizeof words);snprintf(deliveryBootId,sizeof deliveryBootId,"%08lx%08lx",static_cast<unsigned long>(words[0]),static_cast<unsigned long>(words[1]));}}
RuntimeStorageAuthority storageAuthority{};
bool ordinaryStorage=false;
bool factoryInterfaceOnly=false;
bool storageAvailable(){return !factoryInterfaceOnly&&(ordinaryStorage||storageAuthority.valid());}
uint64_t retryStorageAfter=0;
// Failed applied-RAM settings do not repeatedly interrupt idle heating.
// A new revision or explicit new save request permits a further attempt.
std::array<uint32_t,4> failedStorageRevisions{};bool failedStorage=false;
uint64_t storageRequestedAt=0;
bool storageRequestLatched=false,storageReceiptSent=false;

// Real target filesystem paths, separate from the isolated USB test NVS.
ProfileSlotIo stopSlots("/littlefs/stop-targets-a.bin","/littlefs/stop-targets-b.bin");
ProfileSlotIo displaySlots("/littlefs/display-prefs-a.bin","/littlefs/display-prefs-b.bin");
StopPreferenceService<ProfileSlotIo> stopPreferences(stopSlots);
DisplayPreferenceService<ProfileSlotIo> displayPreferences(displaySlots);
ProfileSlotIo nameSlots("/littlefs/name-a.bin","/littlefs/name-b.bin");
MachineNameService<ProfileSlotIo> machineName(nameSlots);
// UI edits stage data; the controller independently withdraws demands
// and owns the Storage transition before service I/O.
ProfileApiReply routeDevicePreferences(const ProfileApiRequest& req,const VerifiedAccess& access,uint64_t now,char* out,size_t cap){
    if(req.path=="/api/v1/commissioning"){
        if(!access.authenticated)return {401,0};
        if(!access.read)return {403,0};
        if(req.method!=ApiMethod::Get||!req.body.empty())return {400,0};
        BoundedTextWriter w{out,cap};w.format("{\"interface_only\":%s,\"quick_pump_recommended\":true}",factoryInterfaceOnly?"true":"false");return w.ok?ProfileApiReply{200,w.pos}:ProfileApiReply{507,0};
    }
    if(factoryInterfaceOnly){
        // This extension precedes all authenticated mutation routes. No
        // controller, storage authority or pump wizard is started in setup.
        // Profile edits are RAM-only; preview and scan do not change storage.
        if(req.method!=ApiMethod::Get&&!ProfileApi::interfaceAction(req))return {409,0};
        if(req.path=="/api/v1/settings"||req.path=="/api/v1/thermal-preferences"){
            if(!access.authenticated)return {401,0};
            if(!access.read)return {403,0};
            if(!req.body.empty())return {400,0};
            BoundedTextWriter w{out,cap};const auto t=thermalJournal.value();
            if(req.path=="/api/v1/settings")w.format("{\"revision\":1,\"brew_temperature_deci_c\":%u}",unsigned(settingsJournal.activeSlot()>=0?settingsJournal.durableDeciC():static_cast<uint16_t>(NativeFactoryProfiles[0].program.temperatureC*10.f+0.5f)));
            else w.format("{\"revision\":1,\"steam_c\":%u,\"brew_delta\":%u,\"brew_offset_half_c\":%u,\"durable\":false}",unsigned(t.steamC),unsigned(t.delta),unsigned(t.offsetHalf));
            return w.ok?ProfileApiReply{200,w.pos}:ProfileApiReply{507,0};
        }
    }
    if(wizard::OperationalPumpService::handles(req.path)){
        if(!access.authenticated)return {401,0};
        if(!access.read)return {403,0};
        if(!operationalPump){
            if(req.method!=ApiMethod::Get||req.path!="/api/v1/calibration/automated"||!req.body.empty())return {409,0};
            BoundedTextWriter w{out,cap};w.append("{\"simulation\":false,\"ready\":false,\"active\":false,\"outcome\":\"idle\",\"saved_revision\":1,\"fixture_ml\":0,\"fixture_g\":0,\"stage_progress\":0,\"state\":0,\"kind\":0,\"stage\":0,\"total\":0,\"session\":\"0\",\"ticket\":\"0\",\"expected_ml\":0,\"flow_level\":0,\"wizard\":{\"schema\":1,\"available\":false}}");return w.ok?ProfileApiReply{200,w.pos}:ProfileApiReply{507,0};
        }
        return operationalPump->handle(req,access,now,pumpAvailable(),out,cap);
    }
    if(req.path=="/api/v1/machine-name")return machineName.handle(req,access,storageAvailable(),out,cap);
    if(req.path=="/api/v1/wifi/save"||req.path=="/api/v1/wifi/forget"){
        if(!access.authenticated)return {401,0};
        if(!access.write||!access.sameOrigin||!access.csrf)return {403,0};
        if(req.method!=ApiMethod::Post)return {405,0};
        if(!req.body.empty())return {400,0};
        if(!out||cap<32)return {507,0};
        if(!requestOperationalWifiSave(now,req.path=="/api/v1/wifi/forget"))return {409,0};
        BoundedTextWriter w{out,cap};w.append("{\"pending\":true}");return w.ok?ProfileApiReply{202,w.pos}:ProfileApiReply{507,0};
    }
    if(req.path=="/api/v1/wifi/scan"||req.path=="/api/v1/wifi/status"){
        if(!access.authenticated)return {401,0};
        if(!access.read)return {403,0};
        if(!req.body.empty())return {400,0};
        if(!out||!cap)return {507,0};
        BoundedTextWriter w{out,cap};
        if(req.path=="/api/v1/wifi/status"){
            if(req.method!=ApiMethod::Get)return {405,0};
            char ssidHex[65]{},ip[16]{};int rssi=0;const bool details=operationalWifiDetails(ssidHex,ip,rssi);
            w.format("{\"mode\":\"%s\",\"save_state\":%u,\"save_status\":\"%s\"",(details||operationalWifiReady())?"station":"offline",unsigned(operationalWifiSaveState()),wifiSaveLabel(operationalWifiSaveState()));
            if(details)w.format(",\"ssid_hex\":\"%s\",\"ip\":\"%s\",\"rssi\":%d",ssidHex,ip,rssi);
            w.append("}");
        }else if(req.method==ApiMethod::Post){
            if(!access.write||!access.sameOrigin||!access.csrf)return {403,0};
            if(!startOperationalWifiScan(now))return {409,0};
            w.append("{\"scanning\":true}");return w.ok?ProfileApiReply{202,w.pos}:ProfileApiReply{507,0};
        }else if(req.method==ApiMethod::Get){
            const auto& scan=operationalWifiScan();const auto state=scan.state();
            w.format("{\"scanning\":%s,\"failed\":%s,\"networks\":[",state==gaggia::webbench::ScanState::Running?"true":"false",state==gaggia::webbench::ScanState::Failed?"true":"false");
            constexpr char hex[]="0123456789abcdef";
            for(size_t i=0;i<scan.count();++i){const auto* row=scan.row(scan.token(),i);if(!row)break;
                char encoded[65]{};for(size_t j=0;j<row->size;++j){const auto v=static_cast<unsigned char>(row->ssid[j]);encoded[2*j]=hex[v>>4];encoded[2*j+1]=hex[v&15];}
                w.format("%s{\"ssid_hex\":\"%s\",\"rssi\":%d,\"supported\":%s}",i?",":"",encoded,int(row->rssi),row->supported?"true":"false");
            }w.append("]}");
        }else return {405,0};
        return w.ok?ProfileApiReply{200,w.pos}:ProfileApiReply{507,0};
    }
    if(runtimeCalibration.handles(req.path)){
        if(!access.authenticated)return {401,0};
        if(!access.read)return {403,0};
        ensureCalibrationBootId();LiveTelemetry live{};(void)peekTelemetry(live);
        return runtimeCalibration.handle(req,access,now,live,storageAvailable()&&storageHandoff.state()==StorageHandoffState::Idle&&(!operationalPump||!operationalPump->active()),deliveryCapture,deliveryBootId,out,cap);
    }
    constexpr std::string_view capturePath="/api/v1/calibration/delivery-capture";
    if(req.path==capturePath||req.path.substr(0,capturePath.size()+1)=="/api/v1/calibration/delivery-capture/"){
        if(!access.authenticated)return {401,0};
        if(!access.read)return {403,0};
        if(!req.body.empty())return {400,0};
        if(!out||cap<512)return {507,0};
        ensureCalibrationBootId();
        auto suffix=req.path.substr(capturePath.size());
        if(req.method==ApiMethod::Post){
            if(!access.write||!access.sameOrigin||!access.csrf)return {403,0};
            if(runtimeCalibration.captureExclusive()||(operationalPump&&operationalPump->active()))return {409,0};
            LiveTelemetry live{};
            if(suffix=="/start"){if(!peekTelemetry(live)||!deliveryCapture.begin(now,live))return {409,0};}
            else if(suffix=="/finish"){if(!peekTelemetry(live)||!deliveryCapture.finish(now,live))return {409,0};}
            else if(suffix=="/cancel")deliveryCapture.cancel();else return {404,0};
        }else if(req.method!=ApiMethod::Get)return {405,0};
        BoundedTextWriter w{out,cap};const auto start=deliveryCapture.initial(),end=deliveryCapture.latest();
        if(suffix.substr(0,6)=="/page/"){
            if(req.method!=ApiMethod::Get)return {405,0};
            auto path=suffix.substr(6);const auto slash=path.find('/');uint32_t token=0,offset=0;
            if(slash==path.npos||!decimalPreference(path.substr(0,slash),token)||!decimalPreference(path.substr(slash+1),offset))return {400,0};
            if(deliveryCapture.state()!=LiveDeliveryCapture::State::Complete||token!=deliveryCapture.token()||offset>=deliveryCapture.size())return {409,0};
            const auto pageSize=std::min<size_t>(16,(cap-96)/180);
            const auto next=std::min<size_t>(offset+pageSize,deliveryCapture.size());
            w.format("{\"boot_id\":\"%s\",\"token\":%u,\"offset\":%u,\"next\":%u,\"windows\":[",deliveryBootId,unsigned(token),unsigned(offset),unsigned(next));
            for(size_t i=offset;i<next;++i){const auto& v=*deliveryCapture.window(i);w.format("%s{\"count_us\":\"%llu\",\"activations\":\"%llu\",\"edge_rate\":%u,\"pressure_us\":\"%llu\",\"pressure_bar\":%.9g}",i==offset?"":",",static_cast<unsigned long long>(v.count.timeUs),static_cast<unsigned long long>(v.count.total),v.count.edgeRate,static_cast<unsigned long long>(v.pressure.time),double(v.pressure.value));}
            w.append("]}");
        }else{
            if(req.method==ApiMethod::Get&&!suffix.empty())return {404,0};
            w.format("{\"boot_id\":\"%s\",\"state\":\"%s\",\"token\":%u,\"shot_id\":\"%llu\",\"count\":%u,\"initial_us\":\"%llu\",\"initial_activations\":\"%llu\",\"edge_rate\":%u,\"end_us\":\"%llu\",\"reference_volume_required\":true}",deliveryBootId,LiveDeliveryCapture::label(deliveryCapture.state()),unsigned(deliveryCapture.token()),static_cast<unsigned long long>(deliveryCapture.shot()),unsigned(deliveryCapture.size()),static_cast<unsigned long long>(start.timeUs),static_cast<unsigned long long>(start.total),start.edgeRate,static_cast<unsigned long long>(end.timeUs));
        }
        return w.ok?ProfileApiReply{200,w.pos}:ProfileApiReply{507,0};
    }
    if(req.path=="/api/v1/calibration/delivery-sample"){
        if(!access.authenticated)return {401,0};
        if(!access.read)return {403,0};
        if(req.method!=ApiMethod::Get)return {405,0};
        if(!req.body.empty())return {400,0};
        if(!out||cap<320)return {507,0};
        LiveTelemetry live{};const bool fresh=peekTelemetry(live)&&live.committed&&displayFresh(now,live)&&live.shotRunning&&live.deliveryCount.valid&&live.deliveryCount.timeUs<=now&&displaySample(live.deliveryCount.timeUs,live.pressure,live.pressureAge)&&!live.view.pressureHeld;
        BoundedTextWriter w{out,cap};
        if(!fresh)w.append("{\"available\":false}");
        else w.format("{\"available\":true,\"shot_id\":\"%llu\",\"count_us\":\"%llu\",\"logical_activations\":\"%llu\",\"edge_rate\":%u,\"pressure_us\":\"%llu\",\"pressure_bar\":%.7g,\"reference_volume_required\":true}",static_cast<unsigned long long>(live.shotId),static_cast<unsigned long long>(live.deliveryCount.timeUs),static_cast<unsigned long long>(live.deliveryCount.total),live.deliveryCount.edgeRate,static_cast<unsigned long long>(live.pressure.time),double(live.pressure.value));
        return w.ok?ProfileApiReply{200,w.pos}:ProfileApiReply{507,0};
    }
    if(req.path=="/api/v1/calibration/sensors"){
        SensorDiagnostic p{},t{};SamplePublication latest{};
        if(!readPressureDiagnostic(p)||!peekPressure(latest)||latest.sequence!=p.publication.sequence)p={};
        if(!readTemperatureDiagnostic(t)||!peekTemperature(latest)||latest.sequence!=t.publication.sequence)t={};
        return sensorDiagnosticsReply(req,access,now,p,t,out,cap);
    }
    if(req.path=="/api/v1/clock"){
        if(!access.authenticated)return {401,0};
        if(!access.read)return {403,0};
        if(req.method!=ApiMethod::Get)return {405,0};
        if(!req.body.empty())return {400,0};
        if(!out||cap<192)return {507,0};
        const auto clock=readOperationalClock(now);const auto p=displayPreferences.value();
        BoundedTextWriter w{out,cap};w.format("{\"state\":\"%s\",\"utc_seconds\":%lld,\"sync_age_seconds\":%llu,\"display_zone\":%d,\"hour12\":%d,\"shot_timer\":%u}",gaggia::webbench::NetworkClock::label(clock.state),static_cast<long long>(clock.utc),static_cast<unsigned long long>(clock.ageSeconds),displayPreferences.readable()?int(p.zone):-1,displayPreferences.readable()?int(p.hour12):-1,displayPreferences.readable()?unsigned(p.shotTimer):1u);
        return w.ok?ProfileApiReply{200,w.pos}:ProfileApiReply{507,0};
    }
    if(req.path=="/api/v1/thermal-preferences"||req.path.substr(0,sizeof("/api/v1/thermal-preferences/")-1)=="/api/v1/thermal-preferences/")return thermalApi.handle(req,access,out,cap);
    if(req.path=="/api/v1/brewing-preferences")return brewingPreferences.handle(req,access,bank,now,out,cap);
    if(req.path=="/api/v1/stop-preferences")return stopPreferences.handle(req,access,{},out,cap,req.method==ApiMethod::Get||storageAvailable());
    if(req.path=="/api/v1/display-preferences")return displayPreferences.handle(req,access,{},out,cap,req.method==ApiMethod::Get||storageAvailable(),true);
    return {404,0};
}
}
namespace gaggia::target {
PhaseLimits operationalProfileLimits(){return limits;} // immutable after prelaunch
MachineName operationalMachineName(){return machineName.readable()?machineName.value():defaultMachineName();}
RuntimeStorageHandoff& runtimeStorageHandoff(){return storageHandoff;}
LaunchState shadowLaunchState();
bool stageRuntimeStorageAuthority(const RuntimeStorageAuthority& authority){
    if(shadowLaunchState()!=LaunchState::Dormant||storageAvailable()||!authority.valid())return false;
    storageAuthority=authority;return true;
}
bool stageRuntimeCalibration(const RuntimeCalibrationPolicy& policy,const PumpCalibration& base,const DeliveryBootInput& input){runtimeCalibration.bindPressureUpdate(operationalPressureUpdates());return shadowLaunchState()==LaunchState::Dormant&&runtimeCalibration.configure(policy,base,input);}
bool operationalInterfaceOnly(){return factoryInterfaceOnly;}
void stageFactoryInterfaceOnly(){factoryInterfaceOnly=true;ordinaryStorage=false;operationalPump.reset();runtimeCalibration.discardBeforeLaunch();}
bool stageOrdinaryRuntimeStorage(){if(shadowLaunchState()!=LaunchState::Dormant||storageAvailable())return false;ordinaryStorage=true;return true;}
void discardRuntimeStorageAuthority(){if(shadowLaunchState()==LaunchState::Dormant){storageAuthority={};ordinaryStorage=false;}}
// Trusted service-owner endpoints only; external authentication not installed.
uint32_t profileCatalogGeneration(){return bank.generation();}
ProfileResult readProfileCatalog(uint32_t generation,size_t offset,CatalogPage& out){return catalogPage(bank,generation,offset,out);}
ProfileResult readProfileDetail(uint32_t generation,uint32_t id,uint32_t revision,ProfileRecord& out){return profileDetail(bank,generation,id,revision,out);}

// The prelaunch owner stages immutable data before task creation; the controller
// applies it once in Startup. No cross-task access to the mutable catalog.
// Prelaunch only, after the existing LittleFS boot mount. The reviewed
// controller config is updated before the controller instance is constructed.
JournalResult restoreBootDelivery(MachineSettings& config,const DeliveryBootInput& input,const BootStoragePermit& permit,DeliveryPreview& preview){
    ProfileSlotIo io("/littlefs/delivery-a.bin","/littlefs/delivery-b.bin");
    if(!input.useLocalImport)return restoreDeliveryCalibration(io,config.calibration,input,permit,preview);
    if(!permit.allowed()||!input.review.allowed()||input.runs||input.count||input.captureBundle||input.captureBundleSize)return JournalResult::Busy;
    DeliveryCalibrationJournal existing;
    const auto stored=existing.boot(io,config.calibration,input.review,permit);
    if(stored==JournalResult::Ok)return existing.apply(config.calibration,input.review,permit)?JournalResult::Ok:JournalResult::Unavailable;
    if(stored!=JournalResult::Empty)return stored;
    constexpr const char* evidencePath="/littlefs/delivery-import.bin";
    ProfileSlotIo evidence(evidencePath,"/littlefs/delivery-import-unused.bin");
    // Only allocate the actual import length, not the maximum 98 KiB on every fit.
    // The prelaunch owner is exclusive; the bounded read still rejects a changed file.
    struct stat st{};if(::stat(evidencePath,&st)!=0)return errno==ENOENT?JournalResult::Unavailable:JournalResult::IoError;
    if(!S_ISREG(st.st_mode)||st.st_size<12||uint64_t(st.st_size)>DeliveryEvidenceImport::MaxSize)return JournalResult::Corrupt;
    const size_t capacity=static_cast<size_t>(st.st_size);
    auto bytes=std::unique_ptr<uint8_t[]>(new(std::nothrow) uint8_t[capacity]);if(!bytes)return JournalResult::Unavailable;
    size_t n=0;const auto read=evidence.read(0,bytes.get(),capacity,n);
    if(read!=SlotRead::Ok)return read==SlotRead::Missing?JournalResult::Unavailable:read==SlotRead::IoError?JournalResult::IoError:JournalResult::Corrupt;
    auto resolved=input;resolved.useLocalImport=false;resolved.captureBundle=bytes.get();resolved.captureBundleSize=n;
    return restoreDeliveryCalibration(io,config.calibration,resolved,permit,preview);
}
bool restoreOperationalPump(const wizard::OperationalPumpPolicy& policy,const MachineSettings& config,const BootStoragePermit& permit){
    if(!policy.reviewed)return true;
    if(!ordinaryStorage||!policy.valid(config)||operationalPump)return false;
    operationalPump.reset(new(std::nothrow) wizard::OperationalPumpService(policy,config.calibration));
    if(!operationalPump)return false;
    const auto r=operationalPump->boot(automatedPumpSlots,permit);
    return r==JournalResult::Ok||r==JournalResult::Empty;
}
wizard::OperationalPumpLink* operationalPumpLink(){return operationalPump?&operationalPump->link():nullptr;}
bool takeOperationalPumpCurve(PumpDeliveryCurve& c){return pumpCurveHandoff.take(c);}
bool applyBootMachinePreferences(MachineShadow& machine){
    if(operationalPump&&!machine.installDeliveryCurve(operationalPump->curve()))return false;
    if(!thermalJournal.ready()||!bootProfile.id)return false;
    const auto p=thermalJournal.value();
    return machine.applyThermalPreferences(float(p.steamC),p.delta!=0,{},true,p.offsetHalf*.5f)&&machine.applyBasketPrefill(brewingPreferences.value().prefill!=0,{},true)&&selection.loadStartup(machine,bootProfile);
}
ProfileResult submitRecipeSelection(uint32_t generation,uint32_t id,uint32_t revision,uint32_t& ticket){return selection.submit(bank,generation,id,revision,ticket);}
ProfileResult submitManualSelection(float flow,float restriction,uint32_t& ticket){return selection.submitManual(flow,restriction,ticket);}
bool takeSelectionReceipt(SelectionReceipt& receipt){return selection.take(receipt);}
RecipeIdentity consumeProfileSelection(MachineShadow& machine,const MachineInput& input,uint64_t now){selection.consume(machine,input,now);settingsMailbox.consume(machine,input);thermalMailbox.consume(machine,input);brewingPreferences.consume(machine,input,now);return selection.selected();}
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
        if(!configureProfileServices(config.phaseLimits)){result={JournalResult::Corrupt,JournalResult::Corrupt};return 0;}
        result=persistence.boot(slots,settingSlots,bank,config,bootPermit);
        // Presentation and suggested stop values only. Do not restore arming.
        // The existing controller/recipe limits remain authoritative.
        if(result.profiles==JournalResult::Ok||result.profiles==JournalResult::Empty){
            (void)stopPreferences.boot({200,200,120},{},bootPermit);
            (void)displayPreferences.boot(bootPermit);
            (void)machineName.boot(bootPermit);
            const auto thermal=thermalJournal.boot(thermalSlots,config,bootPermit);
            if(thermal!=JournalResult::Ok&&thermal!=JournalResult::Empty)result.settings=thermal;
            // Default to the first immutable factory profile, not an arbitrary
            // mutable record or the previous fixture's manual-flow selection.
            const auto r=brewingJournal.boot(brewingSlots,bank,bootPermit);
            if((r==JournalResult::Ok||r==JournalResult::Empty)&&brewingPreferences.boot(bank)){
                const auto* chosen=bank.find(brewingPreferences.value().id);if(chosen)bootProfile=*chosen;else result.profiles=JournalResult::Unavailable;
            }else result.settings=r==JournalResult::Ok||r==JournalResult::Empty?JournalResult::Unavailable:r;
        }
    }else {
        result=persistence.commit(slots,settingSlots,bank,settingsMailbox.snapshot(),config,writePermit);
        const auto r=thermalJournal.commit(thermalSlots,thermalMailbox.snapshot(),config,writePermit);
        if(r!=JournalResult::Ok&&r!=JournalResult::Unchanged)result.settings=r;
        brewingPreferences.poll();
        if(!brewingPreferences.pending()&&brewingPreferences.reconcile(bank)&&(result.profiles==JournalResult::Ok||result.profiles==JournalResult::Unchanged)){
            const auto br=brewingJournal.commit(brewingSlots,brewingPreferences.value(),bank,writePermit);
            if(br!=JournalResult::Ok&&br!=JournalResult::Unchanged)result.settings=br;
        }else if(brewingPreferences.pending()||!brewingPreferences.reconcile(bank))result.settings=JournalResult::Busy;
    }
    return 1;
}
namespace gaggia::target {
MachineSettings& bootRuntimeConfig();
bool peekTelemetry(LiveTelemetry&);
// Commit previously controller-accepted values in the exclusive Storage
// window. Historical external-authority fixtures remain optional. Native
// output-off, reset and cache-off behavior still require target qualification.
void pollRuntimeStorage(uint64_t now){
    if(!storageAvailable())return;
    auto& a=storageAuthority;
    const auto settings=settingsMailbox.snapshot();
    const auto thermal=thermalMailbox.snapshot();
    const auto status=persistence.status(bank,settings);
    const std::array<uint32_t,4> revisions{bank.generation(),settings.revision,thermal.revision,brewingPreferences.revision()};
    const bool settingsDirty=status.profiles==DurabilityState::Changed||status.settings==DurabilityState::Changed||
        (status.profiles==DurabilityState::NoRecord&&bank.generation()>0)||
        (status.settings==DurabilityState::NoRecord&&settings.revision>1)||
        (thermal.revision&&(thermal.revision>1||thermalJournal.needsMigration())&&!thermalApi.durable())||
        (brewingPreferences.revision()>1&&!brewingPreferences.durable());
    if(storageHandoff.state()==StorageHandoffState::Idle&&runtimeCalibration.expired(now))runtimeCalibration.finish(false);
    const bool ordinaryDirty=(settingsDirty&&(!failedStorage||revisions!=failedStorageRevisions))||stopPreferences.pending()||displayPreferences.pending()||machineName.pending()||operationalWifiStoragePending()||runtimeCalibration.pending();
    const bool wizardActive=operationalPump&&operationalPump->active();
    const bool wizardSave=operationalPump&&operationalPump->savePending();
    const bool dirty=wizardActive?wizardSave:ordinaryDirty;
    // Ordinary mode requests a save, not actuation permission. Only the
    // controller enters Storage after revoking output grants, and cannot
    // resume until all synchronous I/O has returned and switches release.
    const auto before=storageHandoff.state();
    const bool requested=ordinaryStorage?(before!=StorageHandoffState::Idle|| (dirty&&now>=retryStorageAfter)):a.requested(a.context);
    auto heldNow=[&](){return ordinaryStorage||a.held(a.context);};
    const bool held=heldNow();
    if(!requested)storageRequestLatched=false;
    const auto state=storageHandoff.state();
    // No telemetry mailbox copy/lock when there is no maintenance work.
    if(state==StorageHandoffState::Idle&&!requested){storageReceiptSent=false;return;}
    LiveTelemetry live{};
    const bool fresh=peekTelemetry(live)&&live.committed&&displayFresh(now,live);
    if(state==StorageHandoffState::Idle){
        storageReceiptSent=false;
        const bool startupPressure=runtimeCalibration.tarePending()&&RuntimeCalibrationService::startupTare(now,live);
        if(requested&&!storageRequestLatched&&held&&fresh&&live.switchesReleased&&(wizardSave?live.view.mode==MachineMode::PumpMaintenance:live.view.mode==MachineMode::Idle||startupPressure)&&live.view.rinse==RinseState::Disarmed){
            if(storageHandoff.request(startupPressure)){wizardStorage=wizardSave;storageRequestLatched=true;storageRequestedAt=now;}
        }
        return;
    }
    const bool expired=now<storageRequestedAt||now-storageRequestedAt>5000000;
    if(state==StorageHandoffState::Requested){if(!requested||!held||expired||(wizardStorage&&!wizardSave))storageHandoff.cancel();return;}
    if(state==StorageHandoffState::Active){
        if(!requested||!held||expired||(wizardStorage&&!wizardSave)){runtimeCalibration.abortLiveIfUnconfirmed();storageHandoff.complete(false);return;}
        if(runtimeCalibration.pending()&&(!fresh||!live.switchesReleased||live.view.fault!=MachineFault::None||(runtimeCalibration.tarePending()&&!RuntimeCalibrationService::coldPressure(now,live)))){runtimeCalibration.abortLiveIfUnconfirmed();storageHandoff.complete(false);return;}
        if(!fresh||live.view.mode!=MachineMode::Storage||live.view.grant.allowed||!live.switchesReleased)return;
        // Same service owner, no concurrent profile or preference mutation.
        // Recheck held contact immediately before and after blocking I/O.
        if(!heldNow()){runtimeCalibration.abortLiveIfUnconfirmed();storageHandoff.complete(false);return;}
        MaintenanceStoragePermit permit{true,true,true,live.view};
        if(wizardStorage){
            const auto result=operationalPump->write(automatedPumpSlots,permit,now);
            if(result==JournalResult::Busy&&!operationalPump->saveWritten())return;
            const bool ok=(result==JournalResult::Ok||result==JournalResult::Unchanged)&&heldNow();
            storageHandoff.complete(ok&&pumpCurveHandoff.put(operationalPump->curve()));return;
        }
        if(runtimeCalibration.pending()){
            SamplePublication latest{};SensorDiagnostic raw{};
            if(runtimeCalibration.pressureSelected()||runtimeCalibration.work()==RuntimeCalibrationService::Work::Point){
                const bool pressure=runtimeCalibration.pressureSelected();
                if(!(pressure?peekPressure(latest):peekTemperature(latest)))latest={};
                if(!(pressure?readPressureDiagnostic(raw):readTemperatureDiagnostic(raw)))raw={};
            }
            const auto result=runtimeCalibration.step(now,permit,latest,raw,runtimeDeliverySlots);
            if(result!=RuntimeCalibrationService::Step::Waiting){const bool ok=result==RuntimeCalibrationService::Step::Ok&&heldNow();if(!ok)runtimeCalibration.abortLiveIfUnconfirmed();storageHandoff.complete(ok,runtimeCalibration.pressureAppliedAt());}
            return;
        }
        PersistenceResult r{};
        gaggia_storage_link_check(false,bootRuntimeConfig(),{},permit,r);
        // These are independent journal records: report each own verified
        // result, and a failed overall maintenance receipt if any fail.
        const auto stop=heldNow()?stopPreferences.flush(permit):JournalResult::Busy;
        const auto display=heldNow()?displayPreferences.flush(permit):JournalResult::Busy;
        const auto name=heldNow()?machineName.flush(permit):JournalResult::Busy;
        const auto wifi=heldNow()?flushOperationalWifiSave(permit):JournalResult::Busy;
        auto ok=[](JournalResult x){return x==JournalResult::Ok||x==JournalResult::Unchanged;};
        storageHandoff.complete(ok(r.profiles)&&ok(r.settings)&&ok(stop)&&ok(display)&&ok(name)&&ok(wifi)&&heldNow());return;
    }
    if(state==StorageHandoffState::FinishedOk||state==StorageHandoffState::FinishedFailed){
        if(wizardStorage){if(!storageReceiptSent){operationalPump->storageFinished(state==StorageHandoffState::FinishedOk);storageReceiptSent=true;}storageHandoff.clear();storageRequestLatched=false;wizardStorage=false;retryStorageAfter=now+5000000;return;}
        if(!storageReceiptSent){const bool calibrationWork=runtimeCalibration.pending();runtimeCalibration.finish(state==StorageHandoffState::FinishedOk);if(!calibrationWork&&state==StorageHandoffState::FinishedFailed){stopPreferences.cancelPending();displayPreferences.cancelPending();machineName.cancelPending();cancelOperationalWifiSave();}storageReceiptSent=true;if(!ordinaryStorage)a.completed(a.context,state==StorageHandoffState::FinishedOk&&held);else {retryStorageAfter=now+5000000;if(!calibrationWork){failedStorage=state==StorageHandoffState::FinishedFailed;failedStorageRevisions=revisions;}}}
        // No repeated transaction until the physical request is released.
        if(ordinaryStorage||!requested){storageHandoff.clear();storageRequestLatched=false;}
    }
}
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
#include "native_nextion_service.h"
#include <esp_timer.h>
namespace {
// Compile-only policy fixture. Not production request limits or authentication.
gaggia::target::ProfileApi profileApi(bank,selection,limits,{20,1000000});
gaggia::target::HmiSelectionBridge hmiSelection;
gaggia::target::HmiSlot<gaggia::target::NativePanelRequest> panelRequests;
gaggia::target::HmiSlot<gaggia::target::NativePanelReply> panelReplies;
gaggia::target::NativePanelService nativePanel;
gaggia::target::HmiSlot<gaggia::target::RinsePanelRequest> rinseRequests;
gaggia::target::HmiSlot<gaggia::target::RinsePanelReply> rinseReplies;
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
gaggia::target::MonitorApi monitorApi({gaggia::target::peekTelemetry,gaggia::target::readShotSummary,gaggia::target::readShotPage,gaggia::target::readAdaptiveRuntimeReport,readRuntimeStatus},&bank);
// Screening envelope from WP26 fixture, not hardware safety limits.
gaggia::target::CommunityPreviewApi communityApi({80000,100000,12000,8000,180000,200000,100000,30000,5000});
#if !defined(GAGGIA_LOCAL_COMMISSIONED_RUNTIME) || GAGGIA_LOCAL_COMMISSIONED_RUNTIME != 1
#define GAGGIA_LEGACY_WIZARD_PROBE 1
gaggia::target::wizard::WizardUiApi calibrationApi;
#else
#define GAGGIA_LEGACY_WIZARD_PROBE 0
#endif
gaggia::target::TemporaryProfileApi temporaryApi(bank,limits,&profileApi);
gaggia::target::AuthenticatedProfileApi authenticatedApi(webSessions,profileApi,&monitorApi,&communityApi,&settingsApi,
#if GAGGIA_LEGACY_WIZARD_PROBE
    &calibrationApi,
#else
    nullptr,
#endif
    &temporaryApi,routeDevicePreferences);
gaggia::target::HeaderAuthenticatedProfileApi headerApi(authenticatedApi);
bool configureProfileServices(PhaseLimits reviewed){
    if(!bank.configureLimits(reviewed)||!temporaryApi.configureLimits(reviewed)||!communityApi.configureLimits(reviewed))return false;
    profileApi.configureLimits(reviewed);limits=reviewed;return true;
}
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
namespace gaggia::target { OnlineProfileService& operationalOnlineProfiles(); HmiSlot<NativePanelRequest>& nativePanelRequests(){return panelRequests;} HmiSlot<NativePanelReply>& nativePanelReplies(){return panelReplies;} HmiSlot<RinsePanelRequest>& rinsePanelRequests(){return rinseRequests;} HmiSlot<RinsePanelReply>& rinsePanelReplies(){return rinseReplies;} HmiSelectionBridge& localHmiSelection(){return hmiSelection;}
#if GAGGIA_LEGACY_WIZARD_PROBE
wizard::WizardUiApi& localCalibrationApiForService(){return calibrationApi;}
void bindCalibrationUiForLocalService(wizard::WizardUiBridge* bridge){calibrationApi.bind(bridge);}
#endif
void pollProfileService(){profileApi.pollSelection();hmiSelection.poll(static_cast<uint64_t>(esp_timer_get_time()),profileApi,bank.generation(),persistence.status(bank,settingsMailbox.snapshot()));settingsApi.poll();thermalApi.poll();brewingPreferences.poll();(void)brewingPreferences.reconcile(bank);
#if GAGGIA_LEGACY_WIZARD_PROBE
    calibrationApi.poll();
#endif
    LiveTelemetry live{};TraceSummary summary{};
    const bool have=peekTelemetry(live),haveSummary=readShotSummary(summary);
    const auto now=static_cast<uint64_t>(esp_timer_get_time());
    if(operationalPump)operationalPump->poll(now,pumpAvailable());
    if(deliveryCapture.state()==LiveDeliveryCapture::State::Recording)deliveryCapture.observe(now,live);
    // No qualified maintenance window yet. This is the same fail-closed
    // permit passed to the authenticated web preference route.
    nativePanel.poll(now,profileApi,bank,stopPreferences,displayPreferences,limits,have?&live:nullptr,haveSummary?&summary:nullptr,readShotPage,{},readOperationalClock(now),&thermalApi,&brewingPreferences,&operationalOnlineProfiles(),storageAvailable(),operationalMachineName().data(),operationalPump.get());
} WebSessions& profileWebSessionsForLocalAuth(){return webSessions;} HeaderAuthenticatedProfileApi& profileHeadersForTransport(){return headerApi;} }
