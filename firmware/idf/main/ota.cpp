// SPDX-License-Identifier: GPL-3.0-or-later
#include "ota.h"
#include "esp_ota_ops.h"
#include "esp_log.h"
#include "esp_partition.h"
#include <string.h>

static const char *TAG = "ota";

void ota_init(void) {
    const esp_partition_t *running = esp_ota_get_running_partition();
    esp_ota_img_states_t st = ESP_OTA_IMG_UNDEFINED;
    if (!running) {
        ESP_LOGW(TAG, "no running partition");
        return;
    }
    if (esp_ota_get_state_partition(running, &st) == ESP_OK) {
        ESP_LOGI(TAG, "running '%s' state=%d", running->label, (int)st);
    }
}

bool ota_pending_verify(void) {
    const esp_partition_t *running = esp_ota_get_running_partition();
    esp_ota_img_states_t st = ESP_OTA_IMG_UNDEFINED;
    if (!running) return false;
    if (esp_ota_get_state_partition(running, &st) != ESP_OK) return false;
    return st == ESP_OTA_IMG_PENDING_VERIFY;
}

esp_err_t ota_begin(size_t content_length, void **out_handle) {
    if (!out_handle) return ESP_ERR_INVALID_ARG;
    *out_handle = NULL;
    if (content_length < 100) {
        ESP_LOGE(TAG, "image too small: %zu bytes", content_length);
        return ESP_ERR_INVALID_SIZE;
    }
    const esp_partition_t *part = esp_ota_get_next_update_partition(NULL);
    if (!part) {
        ESP_LOGE(TAG, "no next OTA partition");
        return ESP_ERR_NOT_FOUND;
    }
    if (content_length > part->size) {
        ESP_LOGE(TAG, "image %zu > slot %lu", content_length, (unsigned long)part->size);
        return ESP_ERR_INVALID_SIZE;
    }
    esp_ota_handle_t h = 0;
    esp_err_t err = esp_ota_begin(part, content_length, &h);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "ota_begin: %s", esp_err_to_name(err));
        return err;
    }
    ESP_LOGI(TAG, "writing to '%s' (%lu bytes)", part->label, (unsigned long)content_length);
    *out_handle = (void *)(uintptr_t)h;
    return ESP_OK;
}

esp_err_t ota_write(void *handle, const void *data, size_t len) {
    if (!handle || !data) return ESP_ERR_INVALID_ARG;
    return esp_ota_write((esp_ota_handle_t)(uintptr_t)handle, data, len);
}

esp_err_t ota_finish(void *handle) {
    esp_ota_handle_t h = (esp_ota_handle_t)(uintptr_t)handle;
    esp_err_t err = esp_ota_end(h);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "ota_end: %s", esp_err_to_name(err));
        return err;
    }
    const esp_partition_t *next = esp_ota_get_next_update_partition(NULL);
    if (!next) {
        ESP_LOGE(TAG, "no next OTA partition");
        return ESP_ERR_NOT_FOUND;
    }
    err = esp_ota_set_boot_partition(next);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "set_boot_partition: %s", esp_err_to_name(err));
        return err;
    }
    ESP_LOGI(TAG, "OTA complete, restarting into '%s'", next->label);
    return ESP_OK;
}

void ota_abort(void *handle) {
    if (!handle) {
        ESP_LOGW(TAG, "ota_abort called with NULL handle");
        return;
    }
    esp_ota_abort((esp_ota_handle_t)(uintptr_t)handle);
}

void ota_mark_healthy(void) {
    if (ota_pending_verify()) {
        esp_err_t err = esp_ota_mark_app_valid_cancel_rollback();
        ESP_LOGI(TAG, "mark_valid: %s", esp_err_to_name(err));
    }
}
