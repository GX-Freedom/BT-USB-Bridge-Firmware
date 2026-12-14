#pragma once
#include "queue.h"
typedef QueueHandle_t SemaphoreHandle_t;  // idf: FreeRTOS-Kernel/include/freertos/semphr.h:42
QueueHandle_t xQueueCreateMutex(const uint8_t ucQueueType);
BaseType_t xQueueSemaphoreTake(QueueHandle_t xQueue, TickType_t xTicksToWait);
#define xSemaphoreCreateMutex() xQueueCreateMutex(1)  // idf: semphr.h:678
#define xSemaphoreTake(xSemaphore, xBlockTime) xQueueSemaphoreTake((xSemaphore), (xBlockTime))  // idf: semphr.h:279
#define xSemaphoreGive(xSemaphore) xQueueGenericSend((QueueHandle_t)(xSemaphore), NULL, 0, 0)  // idf: semphr.h:428
