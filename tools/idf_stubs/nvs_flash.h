#pragma once
#include <stdint.h>
#include "esp_err.h"
typedef uint32_t nvs_handle_t;
#define ESP_ERR_NVS_NO_FREE_PAGES 1
#define ESP_ERR_NVS_NEW_VERSION_FOUND 2
#define ESP_ERR_NVS_NOT_FOUND 0x1102
#define ESP_ERR_NVS_INVALID_LENGTH 0x1105
const char *esp_err_to_name(esp_err_t err);
#define NVS_READONLY 0
#define NVS_READWRITE 1
typedef enum { NVS_TYPE_U8 = 1, NVS_TYPE_I32 = 4, NVS_TYPE_STR = 8, NVS_TYPE_BLOB = 0x42 } nvs_type_t;
esp_err_t nvs_flash_init(); esp_err_t nvs_flash_erase();
esp_err_t nvs_open(const char*, int, nvs_handle_t*); esp_err_t nvs_get_i32(nvs_handle_t, const char*, int32_t*); void nvs_close(nvs_handle_t);
esp_err_t nvs_commit(nvs_handle_t); esp_err_t nvs_erase_key(nvs_handle_t, const char*); esp_err_t nvs_erase_all(nvs_handle_t);
esp_err_t nvs_set_str(nvs_handle_t, const char*, const char*); esp_err_t nvs_set_i32(nvs_handle_t, const char*, int32_t);
esp_err_t nvs_set_blob(nvs_handle_t, const char*, const void*, size_t); esp_err_t nvs_get_blob(nvs_handle_t, const char*, void*, size_t*);
esp_err_t nvs_get_u8(nvs_handle_t, const char*, uint8_t*); esp_err_t nvs_set_u8(nvs_handle_t, const char*, uint8_t);
esp_err_t nvs_get_stats(const char*, void*);
