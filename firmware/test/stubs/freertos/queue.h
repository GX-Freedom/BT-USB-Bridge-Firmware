#pragma once
#include "FreeRTOS.h"
typedef struct QueueDefinition* QueueHandle_t;  // idf: FreeRTOS-Kernel/include/freertos/queue.h:55
QueueHandle_t xQueueGenericCreate(const UBaseType_t, const UBaseType_t, const uint8_t);
BaseType_t xQueueGenericSend(QueueHandle_t, const void* const, TickType_t, const BaseType_t);
#define xQueueCreate(uxQueueLength, uxItemSize) xQueueGenericCreate((uxQueueLength), (uxItemSize), 0)  // idf: queue.h:149
#define xQueueSend(xQueue, pvItemToQueue, xTicksToWait) xQueueGenericSend((xQueue), (pvItemToQueue), (xTicksToWait), 0)  // idf: queue.h:469
BaseType_t xQueueReceive(QueueHandle_t xQueue, void* const pvBuffer, TickType_t xTicksToWait);  // idf: queue.h:825
