// SPDX-License-Identifier: GPL-3.0-or-later
#include "thermal.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "driver/temperature_sensor.h"
#include "esp_log.h"
#include "esp_timer.h"
#include <string.h>

static const char *TAG = "thermal";
static temperature_sensor_handle_t s_sensor = NULL;
static SemaphoreHandle_t s_mux = NULL;
static thermal_state_t s_state = THERMAL_OK;
static float s_last_c = 0.0f;

static const int WINDOW_S = 60;
static uint8_t s_active_hist[60];
static int s_hist_idx = 0;

static bool     s_cam_active = false;
static bool     s_continuous = false;
static int64_t  s_continuous_since_ms = 0;
static int64_t  s_rest_until_ms = 0;          // continuous preview is resting until then
static int64_t  s_throttle_until_ms = 0;

static const uint32_t DUTY_BUDGET_OK_MS    = 12000;
static const uint32_t DUTY_BUDGET_WARN_MS  = 6000;
static const uint32_t CONTINUOUS_MAX_MS    = 5 * 60 * 1000;
static const uint32_t CONTINUOUS_WARN_MS   = 2 * 60 * 1000;
static const int64_t  CONTINUOUS_REST_MS   = 60000;
static const int64_t  THROTTLE_LIMIT_MS    = 30000;
static const int64_t  THROTTLE_CRITICAL_MS = 60000;

static const float TEMP_WARN_C     = 65.0f;
static const float TEMP_LIMIT_C    = 75.0f;
static const float TEMP_CRITICAL_C = 82.0f;

static inline int64_t now_ms(void) { return esp_timer_get_time() / 1000; }

static void sample_task(void *arg) {
    (void)arg;
    while (true) {
        float t = 0.0f;
        if (s_sensor) temperature_sensor_get_celsius(s_sensor, &t);
        xSemaphoreTake(s_mux, portMAX_DELAY);
        s_last_c = t;
        thermal_state_t ns = THERMAL_OK;
        if      (t >= TEMP_CRITICAL_C) ns = THERMAL_CRITICAL;
        else if (t >= TEMP_LIMIT_C)    ns = THERMAL_LIMIT;
        else if (t >= TEMP_WARN_C)     ns = THERMAL_WARN;
        if (ns != s_state) {
            ESP_LOGW(TAG, "state %s -> %s (SoC %.1f C)",
                     thermal_state_name(s_state), thermal_state_name(ns), t);
        }
        s_state = ns;
        s_active_hist[s_hist_idx] = (s_cam_active && !s_continuous) ? 1 : 0;
        s_hist_idx = (s_hist_idx + 1) % WINDOW_S;
        xSemaphoreGive(s_mux);
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

void thermal_init(void) {
    if (!s_mux) s_mux = xSemaphoreCreateMutex();
    memset(s_active_hist, 0, sizeof(s_active_hist));
    // Must fit inside ONE of the ESP32-S3 ranges (50..125, 20..100, -10..80, -30..50, -40..20);
    // anything wider (e.g. -10..85) makes the install fail and the protection never sees a temperature.
    temperature_sensor_config_t cfg = TEMPERATURE_SENSOR_CONFIG_DEFAULT(20, 100);
    if (temperature_sensor_install(&cfg, &s_sensor) != ESP_OK || !s_sensor) {
        ESP_LOGW(TAG, "SoC temp sensor unavailable; duty-cycle guard still active");
        s_sensor = NULL;
    } else {
        temperature_sensor_enable(s_sensor);
    }
    xTaskCreatePinnedToCore(sample_task, "thermal", 3072, NULL, 3, NULL, 1);
}

thermal_state_t thermal_state(void) {
    xSemaphoreTake(s_mux, portMAX_DELAY);
    thermal_state_t s = s_state;
    xSemaphoreGive(s_mux);
    return s;
}

float thermal_soc_celsius(void) {
    xSemaphoreTake(s_mux, portMAX_DELAY);
    float t = s_last_c;
    xSemaphoreGive(s_mux);
    return t;
}

const char *thermal_state_name(thermal_state_t s) {
    switch (s) {
        case THERMAL_OK:       return "ok";
        case THERMAL_WARN:     return "warn";
        case THERMAL_LIMIT:    return "limit";
        case THERMAL_CRITICAL: return "critical";
    }
    return "?";
}

void thermal_cam_set_continuous(bool on) {
    xSemaphoreTake(s_mux, portMAX_DELAY);
    if (on != s_continuous) {
        s_continuous = on;
        memset(s_active_hist, 0, sizeof(s_active_hist));
        s_hist_idx = 0;
        s_rest_until_ms = 0;
        if (on) s_continuous_since_ms = now_ms();
        ESP_LOGI(TAG, "continuous mode %s", on ? "ON" : "OFF");
    }
    xSemaphoreGive(s_mux);
}

bool thermal_cam_allowed(const char **reason) {
    xSemaphoreTake(s_mux, portMAX_DELAY);
    thermal_state_t st = s_state;
    bool     cont            = s_continuous;
    int64_t  throttle_until  = s_throttle_until_ms;
    uint32_t used_s = 0;
    for (int i = 0; i < WINDOW_S; i++) used_s += s_active_hist[i];
    xSemaphoreGive(s_mux);

    if (st == THERMAL_CRITICAL) { if (reason) *reason = "soc_critical"; return false; }
    if (st == THERMAL_LIMIT)    { if (reason) *reason = "soc_limit";    return false; }

    if (throttle_until != 0 && now_ms() < throttle_until) {
        if (reason) *reason = "post_throttle_cooldown";
        return false;
    }

    if (cont) {                     // the sensor already runs: a photo is fine (the preview has thermal_cam_stream_allowed)
        if (reason) *reason = "ok";
        return true;
    }

    uint32_t budget = (st == THERMAL_WARN) ? DUTY_BUDGET_WARN_MS : DUTY_BUDGET_OK_MS;
    if (used_s * 1000U >= budget) {
        if (reason) *reason = "duty_budget";
        return false;
    }
    if (reason) *reason = "ok";
    return true;
}

// The continuous preview: after a long run it rests for a while and then resumes by itself.
bool thermal_cam_stream_allowed(const char **reason) {
    if (!thermal_cam_allowed(reason)) return false;
    bool ok = true;
    xSemaphoreTake(s_mux, portMAX_DELAY);
    if (s_continuous) {
        int64_t now = now_ms();
        int64_t cap = (s_state == THERMAL_WARN) ? CONTINUOUS_WARN_MS : CONTINUOUS_MAX_MS;
        if (now >= s_rest_until_ms && now - s_continuous_since_ms >= cap) {
            s_rest_until_ms = now + CONTINUOUS_REST_MS;
            s_continuous_since_ms = s_rest_until_ms;     // the next run is counted from the end of the rest
            ESP_LOGI(TAG, "continuous preview rests %lld s", (long long)(CONTINUOUS_REST_MS / 1000));
        }
        ok = now >= s_rest_until_ms;
    }
    xSemaphoreGive(s_mux);
    if (!ok && reason) *reason = "continuous_rest";
    return ok;
}

bool thermal_cam_mark_active(void) {
    xSemaphoreTake(s_mux, portMAX_DELAY);
    bool hot = (s_state == THERMAL_LIMIT || s_state == THERMAL_CRITICAL);
    if (!hot) {
        s_cam_active = true;
    } else {
        int64_t cooldown = (s_state == THERMAL_CRITICAL)
            ? THROTTLE_CRITICAL_MS
            : THROTTLE_LIMIT_MS;
        s_throttle_until_ms = now_ms() + cooldown;
    }
    xSemaphoreGive(s_mux);
    return !hot;
}

void thermal_cam_mark_standby(void) {
    xSemaphoreTake(s_mux, portMAX_DELAY);
    s_cam_active = false;
    if (s_state == THERMAL_LIMIT) {
        s_throttle_until_ms = now_ms() + THROTTLE_LIMIT_MS;
    } else if (s_state == THERMAL_CRITICAL) {
        s_throttle_until_ms = now_ms() + THROTTLE_CRITICAL_MS;
    }
    xSemaphoreGive(s_mux);
}

uint32_t thermal_cam_active_ms_recent(void) {
    xSemaphoreTake(s_mux, portMAX_DELAY);
    uint32_t result;
    if (s_continuous) {
        int64_t run = now_ms() - s_continuous_since_ms;
        if (run < 0) run = 0;
        if (run > 60000) run = 60000;
        result = (uint32_t)run;
    } else {
        uint32_t sum = 0;
        for (int i = 0; i < WINDOW_S; i++) sum += s_active_hist[i];
        result = sum * 1000U;
    }
    xSemaphoreGive(s_mux);
    return result;
}
