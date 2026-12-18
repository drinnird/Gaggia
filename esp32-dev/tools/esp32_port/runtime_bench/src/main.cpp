// Standalone, USB-only. ALL machine inputs and outputs are synthetic values.
// No machine adapter, sensor, GPIO, physical timer, Wi-Fi or persistent data.
#include <Arduino.h>
#include <esp_arduino_version.h>
#include <esp_idf_version.h>
#include <esp_heap_caps.h>
#include <esp_system.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/queue.h>
#include <atomic>
#include <optional>
#include "BenchScenario.h"
static_assert(ESP_ARDUINO_VERSION==ESP_ARDUINO_VERSION_VAL(2,0,17),"Pinned Arduino SDK");
static_assert(ESP_IDF_VERSION==ESP_IDF_VERSION_VAL(4,4,7),"Pinned IDF");
#if !defined(CONFIG_IDF_TARGET_ESP32)
#error Original ESP32 only
#endif
using namespace gaggia::bench;
namespace {
constexpr uint32_t caps=MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT;
constexpr unsigned rates[]={50,60,100,120};
struct Publication {uint32_t epoch=0;gaggia::target::LiveTelemetry sample{};};
struct ControlReport {uint32_t epoch=0,rate=0,loaded=0,complete=0,skipped=0,lateMax=0,execMax=0,overBudget=0,deadlineMiss=0,stack=0;uint64_t execTotal=0;Result result{};};
struct ServiceReport {uint32_t epoch=0,reads=0,frames=0,bytes=0,errors=0,maxUs=0,stack=0;};
static_assert(std::is_trivially_copyable<Publication>::value,"queue payload");
QueueHandle_t sampleQueue=nullptr,controlQueue=nullptr,serviceQueue=nullptr,completedQueue=nullptr;
StaticQueue_t sampleQ{},controlQ{},serviceQ{},completedQ{};
alignas(4) uint8_t sampleBytes[sizeof(Publication)],controlBytes[sizeof(ControlReport)],serviceBytes[sizeof(ServiceReport)],completedBytes[4*sizeof(ControlReport)];
std::optional<Scenario> scenario;std::optional<Service> service;
std::atomic<uint32_t> failures{0};TaskHandle_t controlHandle=nullptr,serviceHandle=nullptr;
uint64_t clockUs(){return uint64_t(esp_timer_get_time());}
uint32_t bounded(uint64_t v){return uint32_t(std::min<uint64_t>(UINT32_MAX,v));}
void controller(void*){
    if(!ulTaskNotifyTake(pdTRUE,portMAX_DELAY)){vTaskDelete(nullptr);return;}
    uint32_t epoch=0;
    for(;;){
        const unsigned rate=rates[(epoch/2)%4];const bool loaded=epoch%2;
        scenario.emplace(rate,true);ControlReport r{};r.epoch=epoch+1;r.rate=rate;r.loaded=loaded;
        Publication pub{};pub.epoch=r.epoch;
        // Exclude construction from the periodic workload. Reset
        // release origin at every epoch: no fictitious catch-up work.
        gaggia::control::Periodic schedule;if(!schedule.start(clockUs(),periodUs)){failures.fetch_or(64);vTaskDelete(nullptr);return;}
        while(scenario->result().steps<stepsPerEpoch){
            const auto before=clockUs();const auto release=schedule.poll(before);if(release.error){failures.fetch_or(64);break;}if(!release.due){vTaskDelay(1);continue;}
            r.skipped+=bounded(release.missed);r.lateMax=std::max(r.lateMax,bounded(release.late));
            const bool ok=scenario->step(loaded,pub.sample);
            // Latest-only, no blocking or service request in controller.
            if(loaded&&xQueueOverwrite(sampleQueue,&pub)!=pdPASS){failures.fetch_or(2);}
            const auto exec=clockUs()-before;r.execTotal+=exec;r.execMax=std::max(r.execMax,bounded(exec));if(exec>=periodUs)++r.overBudget;if(exec>=periodUs-release.late%periodUs)++r.deadlineMiss;
            r.result=scenario->result();
            if(!ok){failures.fetch_or(4);break;}
            if(r.result.steps%200==0){r.stack=uxTaskGetStackHighWaterMark(nullptr);xQueueOverwrite(controlQueue,&r);}
        }
        r.complete=r.result.steps==stepsPerEpoch&&!r.result.failures;r.stack=uxTaskGetStackHighWaterMark(nullptr);xQueueOverwrite(controlQueue,&r);
        if(xQueueSend(completedQueue,&r,0)!=pdPASS)failures.fetch_or(8);
        if(!r.complete||failures.load()){vTaskDelete(nullptr);return;}
        ++epoch;
        if(!epoch){failures.fetch_or(16);vTaskDelete(nullptr);return;}
    }
}
void services(void*){
    if(!ulTaskNotifyTake(pdTRUE,portMAX_DELAY)){vTaskDelete(nullptr);return;}
    ServiceReport r{};Publication p{};
    for(;;){
        if(xQueueReceive(sampleQueue,&p,pdMS_TO_TICKS(20))==pdPASS){
            if(p.epoch!=r.epoch){r={};r.epoch=p.epoch;service.emplace();}
            const auto start=clockUs();const auto out=service->consume(p.sample);
            r.maxUs=std::max(r.maxUs,bounded(clockUs()-start));++r.reads;r.frames+=out.frames;r.bytes+=out.bytes;r.errors+=out.errors;
            if(out.errors)failures.fetch_or(32);
            r.stack=uxTaskGetStackHighWaterMark(nullptr);xQueueOverwrite(serviceQueue,&r);
        }
        // Deliberately high synthetic load: up to 200 JSON and display/trace
        // service calls per second, bounded by latest-only controller queue.
        vTaskDelay(1);
    }
}
unsigned long long u64(uint64_t v){return static_cast<unsigned long long>(v);}
void printEpoch(const ControlReport& r){
    Serial.printf("EPOCH epoch=%u rate=%u load=%u complete=%u steps=%u modes=%u logical_activations=%llu digest=%llu scenario_failures=%u skipped=%u max_late_us=%u max_exec_us=%u mean_exec_us=%llu over_budget=%u deadline_miss=%u control_stack_raw=%u\r\n",r.epoch,r.rate,r.loaded,r.complete,r.result.steps,r.result.modes,u64(r.result.activations),u64(r.result.digest),r.result.failures,r.skipped,r.lateMax,r.execMax,u64(r.result.steps?r.execTotal/r.result.steps:0),r.overBudget,r.deadlineMiss,r.stack);
}
ControlReport previous{};bool havePrevious=false;uint32_t pairs=0,pairFailures=0;
}
void setup(){
    Serial.begin(115200);Serial.println("GAGGIA WP54 RUNTIME USB BENCH - MACHINE DISCONNECTED");
    Serial.printf("reset_reason=%u flash_bytes=%lu period_us=5000 synthetic_only=1 wifi=0 hardware_outputs=0 tick_hz=%u\r\n",unsigned(esp_reset_reason()),static_cast<unsigned long>(ESP.getFlashChipSize()),unsigned(configTICK_RATE_HZ));
    sampleQueue=xQueueCreateStatic(1,sizeof(Publication),sampleBytes,&sampleQ);controlQueue=xQueueCreateStatic(1,sizeof(ControlReport),controlBytes,&controlQ);serviceQueue=xQueueCreateStatic(1,sizeof(ServiceReport),serviceBytes,&serviceQ);completedQueue=xQueueCreateStatic(4,sizeof(ControlReport),completedBytes,&completedQ);
    if(!sampleQueue||!controlQueue||!serviceQueue||!completedQueue){failures.store(1);return;}
    if(xTaskCreatePinnedToCore(services,"bench_service",8192,nullptr,2,&serviceHandle,0)!=pdPASS){failures.store(1);return;}
    if(xTaskCreatePinnedToCore(controller,"bench_control",8192,nullptr,4,&controlHandle,1)!=pdPASS){vTaskDelete(serviceHandle);failures.store(1);return;}
    xTaskNotifyGive(serviceHandle);xTaskNotifyGive(controlHandle);
}
void loop(){
    vTaskDelay(pdMS_TO_TICKS(1000));ControlReport r{};ServiceReport s{};
    if(completedQueue)while(xQueueReceive(completedQueue,&r,0)==pdPASS){
        printEpoch(r);
        if(!r.loaded){previous=r;havePrevious=true;}
        else {ServiceReport loadedReport{};xQueuePeek(serviceQueue,&loadedReport,0);const bool loadObserved=loadedReport.epoch==r.epoch&&loadedReport.reads>0&&loadedReport.frames==loadedReport.reads&&!loadedReport.errors;const bool equal=havePrevious&&previous.epoch+1==r.epoch&&previous.rate==r.rate&&previous.complete&&r.complete&&previous.result.digest==r.result.digest&&previous.result.activations==r.result.activations&&previous.result.modes==r.result.modes;
            ++pairs;if(!equal)++pairFailures;Serial.printf("PAIR rate=%u match=%u load_observed=%u loaded_reads=%u pairs=%u pair_failures=%u\r\n",r.rate,unsigned(equal),unsigned(loadObserved),loadedReport.reads,pairs,pairFailures);havePrevious=false;}
    }
    if(controlQueue)xQueuePeek(controlQueue,&r,0);
    if(serviceQueue)xQueuePeek(serviceQueue,&s,0);
    Serial.printf("STATUS uptime_us=%llu epoch=%u steps=%u skipped=%u max_late_us=%u max_exec_us=%u over_budget=%u deadline_miss=%u service_epoch=%u service_reads=%u service_frames=%u service_bytes=%u service_errors=%u service_max_us=%u internal_free=%lu internal_min=%lu internal_largest=%lu control_stack_raw=%u service_stack_raw=%u loop_stack_raw=%u failures=%u\r\n",u64(clockUs()),r.epoch,r.result.steps,r.skipped,r.lateMax,r.execMax,r.overBudget,r.deadlineMiss,s.epoch,s.reads,s.frames,s.bytes,s.errors,s.maxUs,static_cast<unsigned long>(heap_caps_get_free_size(caps)),static_cast<unsigned long>(heap_caps_get_minimum_free_size(caps)),static_cast<unsigned long>(heap_caps_get_largest_free_block(caps)),r.stack,s.stack,unsigned(uxTaskGetStackHighWaterMark(nullptr)),unsigned(failures.load()));
}
