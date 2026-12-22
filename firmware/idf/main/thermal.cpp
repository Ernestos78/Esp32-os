// SPDX-License-Identifier: GPL-3.0-or-later
#include "thermal.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "driver/temperature_sensor.h"
#include "esp_log.h"
#include "esp_timer.h"
#include <cmath>
#include <string.h>

static const char *TAG = "thermal";
static temperature_sensor_handle_t s_sensor = NULL;
static SemaphoreHandle_t s_mux = NULL;
static thermal_state_t s_state = THERMAL_OK;
static float s_last_c = NAN;   /* NAN = no reading yet, never pretend "cool" */

static const int WINDOW_S = 60;
static uint8_t s_active_hist[60];
static int s_hist_idx = 0;

static bool     s_cam_active = false;
static bool     s_continuous = false;
static int64_t  s_continuous_since_ms = 0;
static int64_t  s_throttle_until_ms = 0;

static const uint32_t DUTY_BUDGET_OK_MS    = 12000;
static const uint32_t DUTY_BUDGET_WARN_MS  = 6000;
static const uint32_t CONTINUOUS_MAX_MS    = 5 * 60 * 1000;
static const int64_t  THROTTLE_LIMIT_MS    = 30000;
static const int64_t  THROTTLE_CRITICAL_MS = 60000;

static const float TEMP_WARN_C     = 65.0f;
static const float TEMP_LIMIT_C    = 75.0f;
static const float TEMP_CRITICAL_C = 79.0f;   /* ESP32-S3 tsens saturates at 80 C (IDF valid range -10..80) */
static const int   TEMP_SENSOR_MIN_C = -10;    /* driver range: -10..80 C (85 is rejected) */
static const int   TEMP_SENSOR_MAX_C = 80;
static const int   SAMPLE_PERIOD_MS  = 1000;

static inline int64_t now_ms(void) { return esp_timer_get_time() / 1000; }

static thermal_state_t state_from_celsius(float t) {
    if (std::isnan(t)) return THERMAL_OK;
    if (t >= TEMP_CRITICAL_C) return THERMAL_CRITICAL;
    if (t >= TEMP_LIMIT_C)    return THERMAL_LIMIT;
    if (t >= TEMP_WARN_C)     return THERMAL_WARN;
    return THERMAL_OK;
}

/* Runs from a dedicated task: a missing/failed sensor must never take the
   whole thermal guard down, so every failure keeps the last good sample. */
static void sample_task(void *arg) {
    (void)arg;
    int fail_streak = 0;
    while (true) {
        float t = NAN;
        esp_err_t err = ESP_ERR_INVALID_STATE;
        if (s_sensor) err = temperature_sensor_get_celsius(s_sensor, &t);
        if (err != ESP_OK || std::isnan(t)) {
            t = NAN;
            if (s_sensor && ++fail_streak % 30 == 1) {
                ESP_LOGW(TAG, "temperature_sensor_get_celsius: %s", esp_err_to_name(err));
            }
        } else {
            fail_streak = 0;
            /* keep the reading inside the calibrated range instead of trusting garbage */
            if (t < (float)TEMP_SENSOR_MIN_C - 20.0f) t = NAN;
            if (t > (float)TEMP_SENSOR_MAX_C) t = (float)TEMP_SENSOR_MAX_C;
        }

        thermal_state_t old;
        thermal_state_t ns;
        xSemaphoreTake(s_mux, portMAX_DELAY);
        old = s_state;
        if (!std::isnan(t)) s_last_c = t;
        ns = state_from_celsius(s_last_c);
        s_state = ns;
        if (ns != old && ns != THERMAL_OK) {
            /* hot: cancel continuous camera mode at once, the camera task polls
               thermal_cam_allowed() and parks the sensor on its next cycle */
            s_continuous = false;
            s_throttle_until_ms = now_ms() +
                (ns == THERMAL_CRITICAL ? THROTTLE_CRITICAL_MS : THROTTLE_LIMIT_MS);
        }
        s_active_hist[s_hist_idx] = (s_cam_active && !s_continuous) ? 1 : 0;
        s_hist_idx = (s_hist_idx + 1) % WINDOW_S;
        xSemaphoreGive(s_mux);

        if (ns != old) {
            if (std::isnan(t)) ESP_LOGW(TAG, "state %s -> %s", thermal_state_name(old), thermal_state_name(ns));
            else ESP_LOGW(TAG, "state %s -> %s (SoC %.1f C)", thermal_state_name(old), thermal_state_name(ns), (double)t);
        }
        vTaskDelay(pdMS_TO_TICKS(SAMPLE_PERIOD_MS));
    }
}

static TaskHandle_t s_task = NULL;

void *thermal_task_handle(void) { return (void *)s_task; }

void thermal_init(void) {
    if (!s_mux) s_mux = xSemaphoreCreateMutex();
    memset(s_active_hist, 0, sizeof(s_active_hist));
    s_hist_idx = 0;
    s_last_c = NAN;
    s_state = THERMAL_OK;

    temperature_sensor_config_t cfg = TEMPERATURE_SENSOR_CONFIG_DEFAULT(TEMP_SENSOR_MIN_C, TEMP_SENSOR_MAX_C);
    esp_err_t err = temperature_sensor_install(&cfg, &s_sensor);
    if (err != ESP_OK || !s_sensor) {
        ESP_LOGE(TAG, "temperature_sensor_install: %s (guard stays active, no SoC reading)", esp_err_to_name(err));
        s_sensor = NULL;
    } else {
        err = temperature_sensor_enable(s_sensor);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "temperature_sensor_enable: %s (guard stays active, no SoC reading)", esp_err_to_name(err));
            temperature_sensor_uninstall(s_sensor);
            s_sensor = NULL;
        }
    }
    if (xTaskCreatePinnedToCore(sample_task, "thermal", 3072, NULL, 3, &s_task, 1) != pdPASS) {
        ESP_LOGE(TAG, "thermal sample task could not be created");
    }
    if (s_sensor) ESP_LOGI(TAG, "SoC sensor on (warn %.0f / limit %.0f / critical %.0f C)",
                           (double)TEMP_WARN_C, (double)TEMP_LIMIT_C, (double)TEMP_CRITICAL_C);
}

bool thermal_sensor_ok(void) { return s_sensor != NULL; }

thermal_state_t thermal_state(void) {
    if (!s_mux) return THERMAL_OK;
    xSemaphoreTake(s_mux, portMAX_DELAY);
    thermal_state_t s = s_state;
    xSemaphoreGive(s_mux);
    return s;
}

float thermal_soc_celsius(void) {
    if (!s_mux) return NAN;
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
    if (!s_mux) return;
    xSemaphoreTake(s_mux, portMAX_DELAY);
    if (on != s_continuous) {
        s_continuous = on;
        memset(s_active_hist, 0, sizeof(s_active_hist));
        s_hist_idx = 0;
        if (on) s_continuous_since_ms = now_ms();
        ESP_LOGI(TAG, "continuous mode %s", on ? "ON" : "OFF");
    }
    xSemaphoreGive(s_mux);
}

bool thermal_cam_allowed(const char **reason) {
    if (!s_mux) { if (reason) *reason = "thermal_uninit"; return false; }
    xSemaphoreTake(s_mux, portMAX_DELAY);
    thermal_state_t st = s_state;
    bool     cont            = s_continuous;
    int64_t  cont_since      = s_continuous_since_ms;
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

    if (cont) {
        uint32_t cap = (st == THERMAL_WARN) ? (2U * 60U * 1000U) : CONTINUOUS_MAX_MS;
        if (now_ms() - cont_since >= (int64_t)cap) {
            if (reason) *reason = "continuous_max";
            return false;
        }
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

bool thermal_cam_mark_active(void) {
    if (!s_mux) return false;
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
    if (!s_mux) return;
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
    if (!s_mux) return 0;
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
