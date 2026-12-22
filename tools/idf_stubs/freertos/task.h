#pragma once
#include "FreeRTOS.h"
typedef void* TaskHandle_t; typedef void (*TaskFunction_t)(void*);
void vTaskDelay(TickType_t); void vTaskDelete(TaskHandle_t);
BaseType_t xTaskCreate(TaskFunction_t, const char*, uint32_t, void*, UBaseType_t, TaskHandle_t*);
BaseType_t xTaskCreatePinnedToCore(TaskFunction_t, const char*, uint32_t, void*, UBaseType_t, TaskHandle_t*, int);
TaskHandle_t xTaskGetCurrentTaskHandle(void);
unsigned int uxTaskGetStackHighWaterMark(TaskHandle_t);
