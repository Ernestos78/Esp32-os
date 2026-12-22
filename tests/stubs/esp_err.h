#ifdef __cplusplus
extern "C" {
#endif
#pragma once
typedef int esp_err_t;
#define ESP_OK 0
#define ESP_FAIL -1
#define ESP_ERR_NO_MEM 0x101
#define ESP_ERR_INVALID_ARG 0x102
#define ESP_ERR_INVALID_STATE 0x103
#define ESP_ERR_INVALID_SIZE 0x104
#define ESP_ERR_NOT_FOUND 0x105
#define ESP_ERR_TIMEOUT 0x107
#define ESP_ERR_NVS_NOT_FOUND 0x1102
#define ESP_ERR_NVS_INVALID_LENGTH 0x1105
const char *esp_err_to_name(esp_err_t err);
#ifndef ESP_ERROR_CHECK
#define ESP_ERROR_CHECK(x) do { (void)(x); } while (0)
#endif
#define ESP_ERROR_CHECK_WITHOUT_ABORT(x) ((void)(x))
#ifdef __cplusplus
}
#endif
