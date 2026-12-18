// Standalone USB-powered module ONLY. No machine connection, no output or
// input GPIO configuration, no machine firmware, no Wi-Fi or project storage.
// Framework/bootloader may initialize their own resources; this is not a
// guarantee about pin voltages during boot. No machine wiring is permitted.
#include <Arduino.h>
#include <esp_arduino_version.h>
#include <esp_idf_version.h>
#include <esp_heap_caps.h>
#include <esp_system.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
static_assert(ESP_ARDUINO_VERSION==ESP_ARDUINO_VERSION_VAL(2,0,17),"Pinned Arduino SDK");
static_assert(ESP_IDF_VERSION==ESP_IDF_VERSION_VAL(4,4,7),"Pinned IDF");
#if !defined(CONFIG_IDF_TARGET_ESP32)
#error Original ESP32 only
#endif
namespace {
constexpr uint32_t caps=MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT;
int64_t previous=0;
}
void setup(){
    Serial.begin(115200);
    Serial.println("GAGGIA WP53 PASSIVE USB BENCH - MACHINE DISCONNECTED");
    Serial.printf("reset_reason=%u flash_bytes=%lu\n",unsigned(esp_reset_reason()),static_cast<unsigned long>(ESP.getFlashChipSize()));
    previous=esp_timer_get_time();
}
void loop(){
    vTaskDelay(pdMS_TO_TICKS(1000));
    const int64_t now=esp_timer_get_time();
    const uint64_t elapsed=now>=previous?uint64_t(now-previous):0;
    previous=now;
    Serial.printf("uptime_us=%llu report_interval_us=%llu internal_free=%lu internal_min=%lu internal_largest=%lu loop_stack_high_water_raw=%lu\n",
        static_cast<unsigned long long>(now),static_cast<unsigned long long>(elapsed),
        static_cast<unsigned long>(heap_caps_get_free_size(caps)),static_cast<unsigned long>(heap_caps_get_minimum_free_size(caps)),
        static_cast<unsigned long>(heap_caps_get_largest_free_block(caps)),static_cast<unsigned long>(uxTaskGetStackHighWaterMark(nullptr)));
}
