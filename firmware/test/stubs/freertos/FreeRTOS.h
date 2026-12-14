#pragma once
#include <stdint.h>
#include <stddef.h>
typedef int BaseType_t;                 // idf: freertos/.../xtensa/include/freertos/portmacro.h:92 (portBASE_TYPE=int)
typedef unsigned int UBaseType_t;       // idf: portmacro.h:93
typedef uint32_t TickType_t;            // idf: portmacro.h:99 (configUSE_16_BIT_TICKS=0)
#define portMAX_DELAY (TickType_t)0xffffffffUL  // idf: portmacro.h:100
#define configTICK_RATE_HZ 1000                 // sdkconfig.h CONFIG_FREERTOS_HZ 1000 (esp32s3 qio_qspi)
#define pdMS_TO_TICKS(xTimeInMs) ((TickType_t)(((TickType_t)(xTimeInMs) * (TickType_t)configTICK_RATE_HZ) / (TickType_t)1000U))  // idf: projdefs.h:46
#define pdTRUE ((BaseType_t)1)                  // idf: projdefs.h:59
#define pdFALSE ((BaseType_t)0)
typedef void (*TaskFunction_t)(void*);  // idf: projdefs.h:40
