// Shared task orchestration for the acquisition and local commissioned setup
// paths. The default SDK probe remains inert.
#include <Arduino.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include "../../target/TaskLaunch.h"
#include "../../target/OperationalBoot.h"
#include "../../target/LocalEnrollment.h"
#include "../../target/StoredEnrollment.h"
#include "../../target/DeliveryCalibrationJournal.h"
#include "../../target/RuntimeStorageHandoff.h"
#include "../../target/ProtectedEnrollmentStore.h"
#include "local_commissioning.h"
#include "legacy_startup_defaults.h"
extern "C" unsigned gaggia_storage_link_check(bool,gaggia::target::MachineSettings&,const gaggia::target::BootStoragePermit&,const gaggia::target::MaintenanceStoragePermit&,gaggia::target::PersistenceResult&);
namespace gaggia::target {
bool initRuntimeMailboxes();
bool prepareShotTrace();void discardShotTraceBeforeLaunch();
bool initRuntimeInputs();
bool restoreControllerCalibration(const control::Policy&,const FitPolicy*,bool allowFactory=false);
bool beginPressureTask(); bool pressureTaskStep();
bool beginTemperatureTask(); bool temperatureTaskStep();
bool beginDisplayTask(); void displayTaskStep();
bool pressureTransportReady();bool temperatureTransportReady();bool displayTransportReady();
bool beginControllerTask(); bool controllerTaskStep(); void stopControllerTask();
void pollOperationalServices(uint64_t now);
void pollRuntimeStorage(uint64_t now);
void operationalOnlineWorker();
void cancelOperationalEnrollmentBeforeService();
namespace {
TaskLaunch launch;TaskHealth health;
// Wait for the task-creation barrier; never touch a peripheral on partial
// launch failure. Task allocation occurs once only, before any acquisition.
bool waitLaunch(){while(launch.state()==LaunchState::Creating)vTaskDelay(1);return launch.run();}
void pressureTask(void*){if(waitLaunch()){const bool started=beginPressureTask();health.initialized(RuntimeRole::Pressure,started&&pressureTransportReady());if(started)while(pressureTaskStep())vTaskDelay(1);}health.exited(RuntimeRole::Pressure);vTaskDelete(nullptr);}
void temperatureTask(void*){if(waitLaunch()){const bool started=beginTemperatureTask();health.initialized(RuntimeRole::Temperature,started&&temperatureTransportReady());if(started)while(temperatureTaskStep())vTaskDelay(1);}health.exited(RuntimeRole::Temperature);vTaskDelete(nullptr);}
void displayTask(void*){if(waitLaunch()){const bool started=beginDisplayTask();health.initialized(RuntimeRole::Display,started&&displayTransportReady());if(started)for(;;){displayTaskStep();vTaskDelay(pdMS_TO_TICKS(20)>0?pdMS_TO_TICKS(20):1);}}health.exited(RuntimeRole::Display);vTaskDelete(nullptr);}
void controllerTask(void*){if(waitLaunch()){const bool started=beginControllerTask();health.initialized(RuntimeRole::Controller,started);if(started){while(controllerTaskStep())vTaskDelay(1);stopControllerTask();}}health.exited(RuntimeRole::Controller);vTaskDelete(nullptr);}
// Separate from the UART and controller, even before network enrollment.
// This is the only periodic owner of profile and calibration API state.
void serviceTask(void*){if(waitLaunch()){health.initialized(RuntimeRole::Service,true);for(;;){pollOperationalServices(static_cast<uint64_t>(esp_timer_get_time()));pollRuntimeStorage(static_cast<uint64_t>(esp_timer_get_time()));vTaskDelay(pdMS_TO_TICKS(20)>0?pdMS_TO_TICKS(20):1);}}health.exited(RuntimeRole::Service);vTaskDelete(nullptr);}
void onlineTask(void*){if(waitLaunch())operationalOnlineWorker();vTaskDelete(nullptr);}
bool create(TaskFunction_t task,const char* name,uint32_t stack,UBaseType_t priority,BaseType_t core){return xTaskCreatePinnedToCore(task,name,stack,nullptr,priority,nullptr,core)==pdPASS;}
}
TaskHealthSnapshot shadowTaskHealth(){return health.snapshot();}
LaunchState shadowLaunchState(){return launch.state();}
// Dedicated peripheral commissioning boot uses the same acquisition owners.
// No controller, display transmitter, network service, filesystem or output
// GPIO is initialized. A failed creation never releases a partial task set.
bool launchPeripheralAcquisition(){
    if(!launch.begin())return false;
    if(!initRuntimeMailboxes()||!initRuntimeInputs())return launch.finish(false);
    const bool created=create(pressureTask,"gaggia-pressure",4096,3,0)&&
        create(temperatureTask,"gaggia-temp",4096,2,0);
    return launch.finish(created);
}
// No controller, output backend, timer or display task in this mode.
// The existing dashboard, authentication and network owners are reused.
void enableFactoryCommissioningCapture();
bool launchFactoryInterface(){
    if(!launch.begin())return false;
    // Real raw acquisition is permitted; there is still no controller, display
    // task or actuator backend. Missing transports publish unavailable samples.
    const bool ready=initRuntimeMailboxes()&&initRuntimeInputs()&&
        create(pressureTask,"gaggia-pressure",4096,3,0)&&
        create(temperatureTask,"gaggia-temp",4096,2,0)&&create(serviceTask,"gaggia-service",8192,1,0)&&create(onlineTask,"gaggia-online",16384,1,0);
    if(!ready)cancelOperationalEnrollmentBeforeService();else enableFactoryCommissioningCapture();
    return launch.finish(ready);
}
bool launchShadowTasks(bool requireInterfaces){
    if(!launch.begin())return false;
    if(!initRuntimeMailboxes()||!prepareShotTrace()){cancelOperationalEnrollmentBeforeService();discardShotTraceBeforeLaunch();return launch.finish(false);}
    // Provisional ESP-IDF stack sizes in bytes; measure high-water marks in
    // a future isolated runtime diagnostic. No task creation during brewing.
    const bool required=create(pressureTask,"gaggia-pressure",4096,3,0)&&
        create(temperatureTask,"gaggia-temp",4096,2,0)&&
        create(controllerTask,"gaggia-control",8192,5,1);
    bool interfaces=false;
    if(required){const bool display=create(displayTask,"gaggia-display",4096,1,0);const bool service=create(serviceTask,"gaggia-service",8192,1,0);interfaces=display&&service;if(interfaces)interfaces=create(onlineTask,"gaggia-online",16384,1,0);}
    const bool start=required&&(!requireInterfaces||interfaces);
    if(!start||!interfaces)cancelOperationalEnrollmentBeforeService();
    if(!start)discardShotTraceBeforeLaunch();
    return launch.finish(start);
}
MachineSettings& bootRuntimeConfig();
JournalResult restoreBootDelivery(MachineSettings&,const DeliveryBootInput&,const BootStoragePermit&,DeliveryPreview&);
JournalResult restoreProtectedEnrollment(const ProtectedEnrollmentBootInput&,const BootStoragePermit&,EnrollmentPlaintext&);
JournalResult restoreCommissionedEnrollment(const EnrollmentAuthority&,const StoredEnrollmentInput*,const BootStoragePermit&,EnrollmentPlaintext&);
bool stageEnrollmentAuthority(const EnrollmentAuthority&);
bool stageLocalEnrollmentStore();
JournalResult restoreLocalEnrollment(const StoredEnrollmentInput*,const BootStoragePermit&,EnrollmentPlaintext&);
void discardEnrollmentAuthority();
bool stageQualifiedController(const MachineSettings&,const Pcbv3aOutputApproval&);
void discardQualifiedController();
bool stageRuntimeStorageAuthority(const RuntimeStorageAuthority&);
bool stageOrdinaryRuntimeStorage();
void stageFactoryInterfaceOnly();
bool stageRuntimeCalibration(const RuntimeCalibrationPolicy&,const PumpCalibration&,const DeliveryBootInput&);
bool restoreOperationalPump(const wizard::OperationalPumpPolicy&,const MachineSettings&,const BootStoragePermit&);
void discardRuntimeStorageAuthority();
bool stageOperationalEnrollment(const EnrollmentInput&,bool);
bool stageOperationalStoredEnrollment(const uint8_t*,size_t,bool,bool);
bool setupIdentityReady(const BootStoragePermit& permit){
    std::unique_ptr<EnrollmentPlaintext> payload(new(std::nothrow) EnrollmentPlaintext);
    return payload&&restoreLocalEnrollment(nullptr,permit,*payload)==JournalResult::Ok;
}
unsigned startFactoryInterface(const BootStoragePermit& permit){
    if(!permit.allowed()||shadowLaunchState()!=LaunchState::Dormant)return unsigned(OperationalBootResult::Denied);
    stageFactoryInterfaceOnly();bootRuntimeConfig()=diagnosticInterfaceDefaults();
    PersistenceResult r{};gaggia_storage_link_check(true,bootRuntimeConfig(),permit,{},r);
    const auto usable=[](JournalResult v){return v==JournalResult::Ok||v==JournalResult::Empty;};
    if(!usable(r.profiles)||!usable(r.settings))return unsigned(OperationalBootResult::StorageFailed);
    std::unique_ptr<EnrollmentPlaintext> payload(new(std::nothrow) EnrollmentPlaintext);
    if(!payload||restoreLocalEnrollment(nullptr,permit,*payload)!=JournalResult::Ok||!stageOperationalStoredEnrollment(payload->data(),payload->Size,true,true))return unsigned(OperationalBootResult::EnrollmentFailed);
    payload.reset();return unsigned(launchFactoryInterface()?OperationalBootResult::Started:OperationalBootResult::LaunchFailed);
}
OperationalBootResult startOperationalShadowInterfaces(const BootStoragePermit& permit,const EnrollmentInput* input,const uint8_t* stored=nullptr,size_t storedSize=0,bool authenticated=false,const MachineSettings* qualifiedConfig=nullptr,const Pcbv3aOutputApproval* qualifiedOutput=nullptr,const DeliveryBootInput* delivery=nullptr,DeliveryPreview* deliveryPreview=nullptr,const RuntimeStorageAuthority* maintenance=nullptr,const ProtectedEnrollmentBootInput* protectedInput=nullptr,const EnrollmentAuthority* enrollmentAuthority=nullptr,const StoredEnrollmentInput* initialEnrollment=nullptr,bool ordinaryEnrollment=false,const wizard::OperationalPumpPolicy* automatedPump=nullptr,const FitPolicy* pressureReview=nullptr){
    // Serialized trusted local owner only. Default call is shadow-only;
    // explicit qualified input stages installation on the actual controller core.
    static OperationalBoot boot;
    if(!permit.allowed())return OperationalBootResult::Denied;
    if(shadowLaunchState()!=LaunchState::Dormant)return OperationalBootResult::AlreadyAttempted;
    if(input&&!validEnrollmentInput(*input))return OperationalBootResult::EnrollmentFailed;
    if(protectedInput&&(input||stored||storedSize||authenticated||enrollmentAuthority||!qualifiedConfig||!protectedInput->access.valid()))return OperationalBootResult::EnrollmentFailed;
    if((initialEnrollment&&!enrollmentAuthority&&!ordinaryEnrollment)||(enrollmentAuthority&&(input||stored||storedSize||authenticated||!qualifiedConfig||!maintenance||!enrollmentAuthority->valid()||!enrollmentAuthority->held(enrollmentAuthority->context))))return OperationalBootResult::EnrollmentFailed;
    if(ordinaryEnrollment&&(input||stored||storedSize||authenticated||protectedInput||enrollmentAuthority||!qualifiedConfig))return OperationalBootResult::EnrollmentFailed;
    if((stored||storedSize||authenticated)&&(input||!stored||storedSize!=StoredEnrollmentPayload::Size||!authenticated))return OperationalBootResult::EnrollmentFailed;
    if(bool(qualifiedConfig)!=bool(qualifiedOutput)||bool(delivery)!=bool(deliveryPreview)||(delivery&&(!qualifiedConfig||!delivery->startupAllowed()))||(maintenance&&(!qualifiedConfig||!maintenance->valid())))return OperationalBootResult::Denied;
    // Heap allocated only at boot; a plaintext buffer is wiped after the
    // authenticated staging call, before any operational task is released.
    std::unique_ptr<EnrollmentPlaintext> protectedPayload;
    bool interfaceOnly=false;
#if defined(GAGGIA_LOCAL_COMMISSIONED_RUNTIME) && GAGGIA_LOCAL_COMMISSIONED_RUNTIME == 1
    const bool allowInterfaceFallback=ordinaryEnrollment;
#else
    constexpr bool allowInterfaceFallback=false;
#endif
    return boot.start(permit,[&](){
        if(qualifiedConfig&&!stageQualifiedController(*qualifiedConfig,*qualifiedOutput))return PersistenceResult{JournalResult::Unavailable,JournalResult::Unavailable};
        if(ordinaryEnrollment&&!stageOrdinaryRuntimeStorage())return PersistenceResult{JournalResult::Unavailable,JournalResult::Unavailable};
        if(maintenance&&!stageRuntimeStorageAuthority(*maintenance))return PersistenceResult{JournalResult::Unavailable,JournalResult::Unavailable};
        PersistenceResult r{};gaggia_storage_link_check(true,bootRuntimeConfig(),permit,{},r);
        // Restore calibration once, with the same boot storage permit, before
        // networking or any sensor/controller task is launched. A missing or
        // invalid record must not silently fall back to fixture coefficients.
        const auto usable=[](JournalResult x){return x==JournalResult::Ok||x==JournalResult::Empty;};
        if(delivery&&usable(r.profiles)&&usable(r.settings)){
            const auto d=restoreBootDelivery(bootRuntimeConfig(),*delivery,permit,*deliveryPreview);
            const bool factory=d==JournalResult::Empty&&delivery->allowFactoryBaseline;
            if(factory)Serial.println(delivery->review.allowed()?"Delivery: factory nominal model; no measured correction.":"Delivery: factory nominal model; legacy six-run journal not selected.");
            if(d!=JournalResult::Ok&&!factory){Serial.println("Machine locked: accepted delivery calibration unavailable.");if(allowInterfaceFallback)interfaceOnly=true;else r.settings=d;}
        }
        if(!interfaceOnly&&automatedPump&&usable(r.profiles)&&usable(r.settings)&&!restoreOperationalPump(*automatedPump,bootRuntimeConfig(),permit)){if(allowInterfaceFallback)interfaceOnly=true;else r.settings=JournalResult::Unavailable;}
        if(!interfaceOnly&&usable(r.profiles)&&usable(r.settings)&&!restoreControllerCalibration(bootRuntimeConfig().policy,pressureReview,delivery&&delivery->allowFactoryBaseline)){
            Serial.println("Machine locked: pressure calibration record is corrupt or incompatible with the active model.");
            if(allowInterfaceFallback)interfaceOnly=true;else r.settings=JournalResult::Unavailable;
        }
        if((protectedInput||enrollmentAuthority||ordinaryEnrollment)&&usable(r.profiles)&&usable(r.settings)){
            protectedPayload.reset(new(std::nothrow) EnrollmentPlaintext);
            auto e=!protectedPayload?JournalResult::Unavailable:ordinaryEnrollment?restoreLocalEnrollment(initialEnrollment,permit,*protectedPayload):enrollmentAuthority?restoreCommissionedEnrollment(*enrollmentAuthority,initialEnrollment,permit,*protectedPayload):restoreProtectedEnrollment(*protectedInput,permit,*protectedPayload);
#if defined(GAGGIA_OPERATIONAL_HTTP)
            if(ordinaryEnrollment&&protectedPayload&&e==JournalResult::Empty&&!initialEnrollment){
                StoredEnrollmentInput offline{};offline.offline=true;offline.httpOnly=true;
                e=restoreLocalEnrollment(&offline,permit,*protectedPayload);
            }
#endif
            const auto network=networkBootDecision(e,ordinaryEnrollment);
            if(network!=NetworkBootDecision::Restore){
                protectedPayload.reset();
                if(network==NetworkBootDecision::Offline)Serial.println("Network identity unavailable; machine startup independent of Wi-Fi.");
                else r.settings=e;
            }
            if(ordinaryEnrollment&&protectedPayload&&!interfaceOnly&&usable(r.settings)&&!stageLocalEnrollmentStore()){
                protectedPayload.reset();Serial.println("Network storage unavailable; continuing offline.");
            }
            if(enrollmentAuthority&&usable(r.settings)&&!stageEnrollmentAuthority(*enrollmentAuthority))r.settings=JournalResult::Unavailable;
        }
        return r;
    },
        [&](){if(protectedPayload){const bool ok=stageOperationalStoredEnrollment(protectedPayload->data(),protectedPayload->Size,true,true);protectedPayload.reset();if(!ok&&ordinaryEnrollment){cancelOperationalEnrollmentBeforeService();discardEnrollmentAuthority();Serial.println("Network staging failed; continuing offline.");return true;}return ok;}return stored?stageOperationalStoredEnrollment(stored,storedSize,true,authenticated):!input||stageOperationalEnrollment(*input,true);},[&](){if(enrollmentAuthority&&(!enrollmentAuthority->held(enrollmentAuthority->context)||!maintenance->held(maintenance->context)))return false;if(interfaceOnly){stageFactoryInterfaceOnly();discardQualifiedController();bootRuntimeConfig()=diagnosticInterfaceDefaults();return launchFactoryInterface();}return launchShadowTasks(true);},[](){cancelOperationalEnrollmentBeforeService();discardQualifiedController();discardRuntimeStorageAuthority();discardEnrollmentAuthority();});
}
}
// Single functional boot entry for a future trusted local commissioning owner.
// Keep the default SDK probe setup inert. No boolean evidence is synthesized.
extern "C" __attribute__((noinline)) unsigned gaggia_qualified_runtime_boot(const gaggia::target::BootStoragePermit& permit,const gaggia::target::MachineSettings& config,const gaggia::target::Pcbv3aOutputApproval& approval,const uint8_t* payload,size_t n,bool authenticated){return unsigned(gaggia::target::startOperationalShadowInterfaces(permit,nullptr,payload,n,authenticated,&config,&approval));}
extern "C" __attribute__((noinline)) unsigned gaggia_tasks_link_check(const gaggia::target::BootStoragePermit& permit,const gaggia::target::EnrollmentInput* input){return unsigned(gaggia::target::startOperationalShadowInterfaces(permit,input));}
// Local trusted boot owner only. The caller, not this adapter, must verify
// protected storage authentication, device binding and anti-rollback evidence.
extern "C" __attribute__((noinline)) unsigned gaggia_restore_enrollment_boot(const gaggia::target::BootStoragePermit& permit,const uint8_t* payload,size_t n,bool authenticated){return unsigned(gaggia::target::startOperationalShadowInterfaces(permit,nullptr,payload,n,authenticated));}
// Passive task-start evidence only; no peripheral access or task launch.
extern "C" __attribute__((noinline)) unsigned gaggia_task_health_link_check(){
    using namespace gaggia::target;
    const auto s=shadowTaskHealth();return unsigned(s.initialized)|(unsigned(s.failed)<<5)|(unsigned(s.exited)<<10)|(unsigned(shadowLaunchState())<<15);
}

// Local, reviewed reference import/reboot. No HTTP or Nextion access to this
// entry; no calibration changes once controller tasks start.
extern "C" __attribute__((noinline)) unsigned gaggia_qualified_runtime_boot_delivery(const gaggia::target::BootStoragePermit& permit,const gaggia::target::MachineSettings& config,const gaggia::target::Pcbv3aOutputApproval& approval,const gaggia::target::DeliveryBootInput& delivery,gaggia::target::DeliveryPreview& preview,const uint8_t* payload,size_t n,bool authenticated){
    preview={};return unsigned(gaggia::target::startOperationalShadowInterfaces(permit,nullptr,payload,n,authenticated,&config,&approval,&delivery,&preview));
}

// One prelaunch composition for reviewed delivery, local maintenance and
// enrollment. Actual physical gate callbacks must come from the trusted
// commissioning owner, never a web or panel flag.
extern "C" __attribute__((noinline)) unsigned gaggia_qualified_runtime_boot_integrated(const gaggia::target::BootStoragePermit& permit,const gaggia::target::MachineSettings& config,const gaggia::target::Pcbv3aOutputApproval& approval,const gaggia::target::DeliveryBootInput& delivery,gaggia::target::DeliveryPreview& preview,const gaggia::target::RuntimeStorageAuthority& maintenance,const uint8_t* payload,size_t n,bool authenticated){
    preview={};return unsigned(gaggia::target::startOperationalShadowInterfaces(permit,nullptr,payload,n,authenticated,&config,&approval,&delivery,&preview,&maintenance));
}

// Protected enrollment + measured delivery + local maintenance, in one
// qualified boot composition. Hardware key/generation/inhibit ownership is
// required from the local caller; no default key, no plaintext fallback.
extern "C" __attribute__((noinline)) unsigned gaggia_qualified_runtime_boot_protected(const gaggia::target::BootStoragePermit& permit,const gaggia::target::MachineSettings& config,const gaggia::target::Pcbv3aOutputApproval& approval,const gaggia::target::DeliveryBootInput& delivery,gaggia::target::DeliveryPreview& preview,const gaggia::target::RuntimeStorageAuthority& maintenance,const gaggia::target::ProtectedEnrollmentBootInput& enrollment){
    preview={};return unsigned(gaggia::target::startOperationalShadowInterfaces(permit,nullptr,nullptr,0,false,&config,&approval,&delivery,&preview,&maintenance,&enrollment));
}

// One real composition entry, callable only by a trusted local board owner.
// Initial credentials are provisioned through the same authenticated A/B store
// as later saves. No initial record is a valid offline boot. Corrupt records
// fail closed. Neither callback evidence nor calibration values are invented.
extern "C" __attribute__((noinline)) unsigned gaggia_local_commissioned_boot(const gaggia::target::BootStoragePermit& permit,const gaggia::target::LocalCommissioning& local,gaggia::target::DeliveryPreview& preview){
    using namespace gaggia::target;preview={};
    if(!permit.allowed()||!local.valid())return unsigned(OperationalBootResult::Denied);
    auto recalibration=local.recalibration;
    if(local.automatedPump.reviewed)recalibration.pump=false; // one active delivery calibration authority
    if((recalibration.valid()||local.delivery.allowFactoryBaseline)&&(!local.ordinaryStorage||!stageRuntimeCalibration(recalibration,local.config.calibration,local.delivery)))return unsigned(OperationalBootResult::Denied);
    return unsigned(startOperationalShadowInterfaces(permit,nullptr,nullptr,0,false,&local.config,&local.output,&local.delivery,&preview,local.ordinaryStorage?nullptr:&local.maintenance,nullptr,local.ordinaryStorage?nullptr:&local.enrollment,local.initialEnrollment,local.ordinaryStorage,&local.automatedPump,local.recalibration.pressure.valid()?&local.recalibration.pressure:nullptr));
}
