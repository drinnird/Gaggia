#pragma once
#include "FreeRTOS.h"
QueueHandle_t xQueueCreateStatic(unsigned,unsigned,uint8_t*,StaticQueue_t*);int xQueueOverwrite(QueueHandle_t,const void*);int xQueueSend(QueueHandle_t,const void*,unsigned);int xQueueReceive(QueueHandle_t,void*,unsigned);int xQueuePeek(QueueHandle_t,void*,unsigned);
