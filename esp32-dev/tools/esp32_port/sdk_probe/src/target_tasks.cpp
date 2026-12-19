// Compile-only task orchestration. Nothing invokes this anchor in setup/loop.
// No physical actuator sink or qualified commissioning caller. The callable
// candidate can restore storage and enroll networking only with local permits.
#include <Arduino.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include "../../target/TaskLaunch.h"
#include "../../target/OperationalBoot.h"
#include "../../target/LocalEnrollment.h"
extern "C" unsigned gaggia_storage_link_check(bool,gaggia::target::MachineSettings&,const gaggia::target::BootStoragePermit&,const gaggia::target::MaintenanceStoragePermit&,gaggia::target::PersistenceResult&);
namespace gaggia::target {
bool initRuntimeMailboxes();
bool beginPressureTask(); bool pressureTaskStep();
bool beginTemperatureTask(); bool temperatureTaskStep();
bool beginDisplayTask(); void displayTaskStep();
bool pressureTransportReady();bool temperatureTransportReady();bool displayTransportReady();
bool beginControllerTask(); bool controllerTaskStep(); void stopControllerTask();
void pollOperationalServices(uint64_t now);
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
void serviceTask(void*){if(waitLaunch()){health.initialized(RuntimeRole::Service,true);for(;;){pollOperationalServices(static_cast<uint64_t>(esp_timer_get_time()));vTaskDelay(pdMS_TO_TICKS(20)>0?pdMS_TO_TICKS(20):1);}}health.exited(RuntimeRole::Service);vTaskDelete(nullptr);}
bool create(TaskFunction_t task,const char* name,uint32_t stack,UBaseType_t priority,BaseType_t core){return xTaskCreatePinnedToCore(task,name,stack,nullptr,priority,nullptr,core)==pdPASS;}
}
TaskHealthSnapshot shadowTaskHealth(){return health.snapshot();}
LaunchState shadowLaunchState(){return launch.state();}
bool launchShadowTasks(bool requireInterfaces){
    if(!launch.begin())return false;
    if(!initRuntimeMailboxes()){cancelOperationalEnrollmentBeforeService();return launch.finish(false);}
    // Provisional ESP-IDF stack sizes in bytes; measure high-water marks in
    // a future isolated runtime diagnostic. No task creation during brewing.
    const bool required=create(pressureTask,"gaggia-pressure",4096,3,0)&&
        create(temperatureTask,"gaggia-temp",4096,2,0)&&
        create(controllerTask,"gaggia-control",8192,5,1);
    bool interfaces=false;
    if(required){const bool display=create(displayTask,"gaggia-display",4096,1,0);const bool service=create(serviceTask,"gaggia-service",8192,1,0);interfaces=display&&service;}
    const bool start=required&&(!requireInterfaces||interfaces);
    if(!start||!interfaces)cancelOperationalEnrollmentBeforeService();
    return launch.finish(start);
}
MachineSettings& bootRuntimeConfig();
bool stageOperationalEnrollment(const EnrollmentInput&,bool);
OperationalBootResult startOperationalShadowInterfaces(const BootStoragePermit& permit,const EnrollmentInput* input){
    // The trusted local owner must prove isolation and serialize this call.
    // This never installs a physical output sink or invokes setup automatically.
    static OperationalBoot boot;
    if(!permit.allowed())return OperationalBootResult::Denied;
    if(shadowLaunchState()!=LaunchState::Dormant)return OperationalBootResult::AlreadyAttempted;
    if(input&&!validEnrollmentInput(*input))return OperationalBootResult::EnrollmentFailed;
    return boot.start(permit,[&](){PersistenceResult r{};gaggia_storage_link_check(true,bootRuntimeConfig(),permit,{},r);return r;},
        [&](){return !input||stageOperationalEnrollment(*input,true);},[&](){return launchShadowTasks(true);},[](){cancelOperationalEnrollmentBeforeService();});
}
}
extern "C" __attribute__((noinline)) unsigned gaggia_tasks_link_check(const gaggia::target::BootStoragePermit& permit,const gaggia::target::EnrollmentInput* input){return unsigned(gaggia::target::startOperationalShadowInterfaces(permit,input));}
// Passive task-start evidence only; no peripheral access or task launch.
extern "C" __attribute__((noinline)) unsigned gaggia_task_health_link_check(){
    using namespace gaggia::target;
    const auto s=shadowTaskHealth();return unsigned(s.initialized)|(unsigned(s.failed)<<5)|(unsigned(s.exited)<<10)|(unsigned(shadowLaunchState())<<15);
}
