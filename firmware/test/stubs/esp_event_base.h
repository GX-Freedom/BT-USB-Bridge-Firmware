#pragma once
#include <stdint.h>
typedef const char* esp_event_base_t;  // idf: esp_event/include/esp_event_base.h:20
typedef void (*esp_event_handler_t)(void* event_handler_arg, esp_event_base_t event_base, int32_t event_id,
                                    void* event_data);  // idf: esp_event_base.h:22
#define ESP_EVENT_DECLARE_BASE(id) extern esp_event_base_t const id  // idf: esp_event_base.h:16
#define ESP_EVENT_ANY_ID -1                                         // idf: esp_event_base.h:30
