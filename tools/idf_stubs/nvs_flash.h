#pragma once
#include <stdint.h>
#include "esp_err.h"
typedef uint32_t nvs_handle_t;
#define ESP_ERR_NVS_NO_FREE_PAGES 1
#define ESP_ERR_NVS_NEW_VERSION_FOUND 2
#define NVS_READONLY 0
#define ESP_ERROR_CHECK(x) (void)(x)
esp_err_t nvs_flash_init(); esp_err_t nvs_flash_erase();
esp_err_t nvs_open(const char*, int, nvs_handle_t*); esp_err_t nvs_get_i32(nvs_handle_t, const char*, int32_t*); void nvs_close(nvs_handle_t);
