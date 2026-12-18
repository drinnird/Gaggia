#pragma once
#include <cstdint>
#define pdTRUE 1
#define pdPASS 1
#define portMAX_DELAY 0xffffffffu
#define configTICK_RATE_HZ 1000
#define pdMS_TO_TICKS(x) (x)
using TaskHandle_t=void*;using QueueHandle_t=void*;struct StaticQueue_t {int placeholder;};
