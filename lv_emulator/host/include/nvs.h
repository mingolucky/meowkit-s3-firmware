#pragma once
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef int esp_err_t;
typedef struct {
    size_t used_entries;
    size_t free_entries;
    size_t total_entries;
    size_t namespace_count;
} nvs_stats_t;
#define ESP_OK 0
#define ESP_ERR_INVALID_ARG 0x102
esp_err_t nvs_get_stats(const char *partition_name, nvs_stats_t *stats);
#ifdef __cplusplus
}
#endif
