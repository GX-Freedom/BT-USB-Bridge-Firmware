// idf = esp_partition/include/esp_partition.h
#pragma once
#include <stddef.h>
#include <stdint.h>
typedef int esp_err_t;  // idf: esp_common/include/esp_err.h
#define ESP_OK 0        // idf: esp_common/include/esp_err.h
typedef enum { ESP_PARTITION_TYPE_DATA = 0x01 } esp_partition_type_t;                 // idf: :52
typedef enum { ESP_PARTITION_SUBTYPE_DATA_SPIFFS = 0x82 } esp_partition_subtype_t;    // idf: :113
typedef struct { uint32_t size; } esp_partition_t;                                    // idf: :142 (쓰는 필드만)
extern "C" const esp_partition_t* esp_partition_find_first(esp_partition_type_t type, esp_partition_subtype_t subtype,
                                                           const char* label);  // idf: :186
extern "C" esp_err_t esp_partition_read(const esp_partition_t* partition, size_t src_offset, void* dst,
                                        size_t size);  // idf: :259
