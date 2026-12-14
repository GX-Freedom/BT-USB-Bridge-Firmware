#pragma once
#include "FreeRTOS.h"
typedef struct tskTaskControlBlock* TaskHandle_t;  // idf: FreeRTOS-Kernel/include/freertos/task.h:93
void vTaskDelay(const TickType_t xTicksToDelay);   // idf: task.h:834
UBaseType_t uxTaskGetStackHighWaterMark(TaskHandle_t xTask);  // idf: task.h:1513
TaskHandle_t xTaskGetCurrentTaskHandle(void);      // idf: task.h:2893
BaseType_t xTaskGenericNotify(TaskHandle_t, UBaseType_t, uint32_t, int, uint32_t*);
uint32_t ulTaskGenericNotifyTake(UBaseType_t, BaseType_t, TickType_t);
#define xTaskNotifyGive(xTaskToNotify) xTaskGenericNotify((xTaskToNotify), 0, 0, 2, NULL)  // idf: task.h:2348 (eIncrement)
#define ulTaskNotifyTake(xClearCountOnExit, xTicksToWait) ulTaskGenericNotifyTake(0, (xClearCountOnExit), (xTicksToWait))  // idf: task.h:2530
// idf: freertos/esp_additions/include/freertos/idf_additions.h:63 (usStackDepth 단위는 바이트)
BaseType_t xTaskCreatePinnedToCore(TaskFunction_t pxTaskCode, const char* const pcName, const uint32_t ulStackDepth,
                                   void* const pvParameters, UBaseType_t uxPriority, TaskHandle_t* const pxCreatedTask,
                                   const BaseType_t xCoreID);
#define taskYIELD()
