// Compile-only task orchestration. Nothing invokes this anchor in setup/loop.
// No physical actuator sink, no Wi-Fi, no flash, no production configuration.
#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include "../../target/TaskLaunch.h"
namespace gaggia::target {
bool initSensorMailboxes();
bool beginPressureTask(); bool pressureTaskStep();
bool beginTemperatureTask(); bool temperatureTaskStep();
bool beginDisplayTask(); void displayTaskStep();
bool beginControllerTask(); bool controllerTaskStep(); void stopControllerTask();
namespace {
TaskLaunch launch;
// Wait for the task-creation barrier; never touch a peripheral on partial
// launch failure. Task allocation occurs once only, before any acquisition.
bool waitLaunch(){while(launch.state()==LaunchState::Creating)vTaskDelay(1);return launch.run();}
void pressureTask(void*){if(waitLaunch()&&beginPressureTask())while(pressureTaskStep())vTaskDelay(1);vTaskDelete(nullptr);}
void temperatureTask(void*){if(waitLaunch()&&beginTemperatureTask())while(temperatureTaskStep())vTaskDelay(1);vTaskDelete(nullptr);}
void displayTask(void*){if(waitLaunch()&&beginDisplayTask())for(;;){displayTaskStep();vTaskDelay(pdMS_TO_TICKS(20)>0?pdMS_TO_TICKS(20):1);}vTaskDelete(nullptr);}
void controllerTask(void*){if(waitLaunch()&&beginControllerTask()){while(controllerTaskStep())vTaskDelay(1);stopControllerTask();}vTaskDelete(nullptr);}
bool create(TaskFunction_t task,const char* name,uint32_t stack,UBaseType_t priority,BaseType_t core){return xTaskCreatePinnedToCore(task,name,stack,nullptr,priority,nullptr,core)==pdPASS;}
}
bool launchShadowTasks(){
    if(!launch.begin())return false;
    if(!initSensorMailboxes())return launch.finish(false);
    // Provisional ESP-IDF stack sizes in bytes; measure high-water marks in
    // a future isolated runtime diagnostic. No task creation during brewing.
    const bool required=create(pressureTask,"gaggia-pressure",4096,3,0)&&
        create(temperatureTask,"gaggia-temp",4096,2,0)&&
        create(controllerTask,"gaggia-control",8192,5,1);
    if(required)create(displayTask,"gaggia-display",4096,1,0); // optional
    return launch.finish(required);
}
}
extern "C" __attribute__((noinline)) unsigned gaggia_tasks_link_check(){return unsigned(gaggia::target::launchShadowTasks());}
