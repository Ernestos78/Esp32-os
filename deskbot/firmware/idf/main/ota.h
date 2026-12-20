// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

void ota_init(void);
bool ota_pending_verify(void);
esp_err_t ota_begin(size_t content_length, void **out_handle);
esp_err_t ota_write(void *handle, const void *data, size_t len);
esp_err_t ota_finish(void *handle);
void      ota_abort(void *handle);
void      ota_mark_healthy(void);

#ifdef __cplusplus
}
#endif
