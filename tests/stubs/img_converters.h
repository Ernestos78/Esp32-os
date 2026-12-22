#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_camera.h"
#ifdef __cplusplus
extern "C" {
#endif
bool fmt2rgb888(const uint8_t *src, size_t len, pixformat_t fmt, uint8_t *rgb);
#ifdef __cplusplus
}
#endif
