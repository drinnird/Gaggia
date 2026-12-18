#pragma once
#include "FreeRTOS.h"
uint32_t ulTaskNotifyTake(int,uint32_t);void vTaskDelete(TaskHandle_t);void vTaskDelay(uint32_t);unsigned uxTaskGetStackHighWaterMark(TaskHandle_t);int xTaskCreatePinnedToCore(void(*)(void*),const char*,unsigned,void*,unsigned,TaskHandle_t*,int);void xTaskNotifyGive(TaskHandle_t);
