// SPDX-License-Identifier: GPL-3.0-or-later
#include "behavior.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_timer.h"
#include <string.h>

static const char *TAG = "behavior";

enum {
    M_NEUTRAL = 0, M_HAPPY, M_SAD, M_THINK, M_ANGRY, M_SLEEPY,
    M_LOVE, M_SURPRISED, M_WINK, M_COOL, M_DIZZY, M_SHY,
    M_EXCITED, M_PARTY, M_CYBER,
};

static const uint8_t IDLE_POOL[] = {
    M_NEUTRAL, M_NEUTRAL, M_HAPPY, M_SLEEPY, M_LOVE,
    M_SURPRISED, M_WINK, M_COOL, M_SHY, M_EXCITED,
};
static const int IDLE_POOL_N = sizeof(IDLE_POOL) / sizeof(IDLE_POOL[0]);

static SemaphoreHandle_t s_mux = NULL;
static behavior_state_t s_state = BEH_IDLE_WANDER;
static int64_t          s_state_enter_ms = 0;
static int64_t          s_dwell_ms = 4000;
static uint8_t          s_mood = M_NEUTRAL;
static uint8_t          s_last_idle_mood = M_NEUTRAL;
static int8_t           s_gaze_x = 0, s_gaze_y = 0;
static int64_t          s_gaze_enter_ms = 0;
static int64_t          s_gaze_dwell_ms = 1500;   /* latched per dwell, not re-rolled every tick */
static int64_t          s_pause_until_ms    = 0;
static int64_t          s_attention_until_ms = 0;
static int64_t          s_listen_until_ms   = 0;
static int64_t          s_think_until_ms    = 0;
static bool             s_was_paused = false;

static inline int64_t now_ms(void) { return esp_timer_get_time() / 1000; }

static uint8_t pick_idle_mood(void) {
    for (int tries = 0; tries < 6; tries++) {
        uint8_t m = IDLE_POOL[esp_random() % IDLE_POOL_N];
        if (m != s_last_idle_mood) return m;
    }
    return M_NEUTRAL;
}

void behavior_init(void) {
    if (!s_mux) s_mux = xSemaphoreCreateMutex();
    if (!s_mux) {
        ESP_LOGE(TAG, "fara mutex: behavior ramane pe valorile implicite");
        return;
    }
    xSemaphoreTake(s_mux, portMAX_DELAY);
    s_state              = BEH_IDLE_WANDER;
    s_state_enter_ms     = now_ms();
    s_gaze_enter_ms      = now_ms();
    s_gaze_dwell_ms      = 1500 + (esp_random() % 2000);
    s_dwell_ms           = 4000;
    s_mood               = M_NEUTRAL;
    s_last_idle_mood     = M_NEUTRAL;
    s_gaze_x             = 0;
    s_gaze_y             = 0;
    s_pause_until_ms     = 0;
    s_attention_until_ms = 0;
    s_listen_until_ms    = 0;
    s_think_until_ms     = 0;
    s_was_paused         = false;
    xSemaphoreGive(s_mux);
}

static void enter_state_locked(behavior_state_t ns) {
    if (ns == s_state) return;
    ESP_LOGI(TAG, "%s -> %s", behavior_state_name(s_state), behavior_state_name(ns));
    s_state = ns;
    s_state_enter_ms = now_ms();
}

void behavior_tick(behavior_frame_t *out) {
    if (!out) return;
    int64_t now = now_ms();
    if (!s_mux) {                     /* the UI must still get a valid frame */
        out->mood = s_mood; out->gaze_x = s_gaze_x; out->gaze_y = s_gaze_y; out->dim = 0;
        return;
    }
    xSemaphoreTake(s_mux, portMAX_DELAY);

    if (s_state == BEH_PAUSED && now >= s_pause_until_ms)
        enter_state_locked(BEH_IDLE_WANDER);
    if (s_state == BEH_ATTENTION_TURN && now >= s_attention_until_ms)
        enter_state_locked(BEH_IDLE_WANDER);
    if (s_state == BEH_LISTENING && now >= s_listen_until_ms) {
        ESP_LOGW(TAG, "LISTENING timed out after 15 s");
        if (s_was_paused && now < s_pause_until_ms) enter_state_locked(BEH_PAUSED);
        else enter_state_locked(BEH_IDLE_WANDER);
        s_was_paused = false;
    }
    if (s_state == BEH_THINKING && now >= s_think_until_ms) {
        ESP_LOGW(TAG, "THINKING timed out after 30 s");
        if (s_was_paused && now < s_pause_until_ms) enter_state_locked(BEH_PAUSED);
        else enter_state_locked(BEH_IDLE_WANDER);
        s_was_paused = false;
    }

    switch (s_state) {
    case BEH_IDLE_WANDER:
        if (now - s_state_enter_ms >= s_dwell_ms) {
            uint8_t m = pick_idle_mood();
            s_last_idle_mood = m;
            s_mood = m;
            s_dwell_ms = 3000 + (esp_random() % 5000);
            s_state_enter_ms = now;
        }
        if (now - s_gaze_enter_ms >= s_gaze_dwell_ms) {
            s_gaze_x = (int8_t)((int)(esp_random() % 5) - 2);
            s_gaze_y = (int8_t)((int)(esp_random() % 3) - 1);
            s_gaze_enter_ms = now;
            s_gaze_dwell_ms = 1500 + (esp_random() % 2000);   /* latch the next dwell's random length */
        }
        break;
    case BEH_ATTENTION_TURN: s_mood = M_NEUTRAL; break;
    case BEH_LISTENING:      s_mood = M_HAPPY;   break;
    case BEH_THINKING:       s_mood = M_THINK;   break;
    case BEH_PAUSED:
        s_mood = M_SLEEPY;
        s_gaze_x = 0; s_gaze_y = 0;
        break;
    }

    out->mood   = s_mood;
    out->gaze_x = s_gaze_x;
    out->gaze_y = s_gaze_y;
    out->dim    = (s_state == BEH_PAUSED) ? 1 : 0;
    xSemaphoreGive(s_mux);
}

void behavior_trigger_attention(int8_t gx, int8_t gy) {
    if (gx < -2) gx = -2;
    if (gx > 2) gx = 2;
    if (gy < -1) gy = -1;
    if (gy > 1) gy = 1;
    if (!s_mux) return;
    xSemaphoreTake(s_mux, portMAX_DELAY);
    /* presence must not cancel an explicit "mod noapte"/pause */
    if (s_state == BEH_PAUSED && now_ms() < s_pause_until_ms) {
        xSemaphoreGive(s_mux);
        return;
    }
    s_gaze_x = gx; s_gaze_y = gy;
    s_attention_until_ms = now_ms() + 2500;
    enter_state_locked(BEH_ATTENTION_TURN);
    xSemaphoreGive(s_mux);
}

void behavior_on_mic_trigger(void) {
    if (!s_mux) return;
    xSemaphoreTake(s_mux, portMAX_DELAY);
    if (s_state != BEH_LISTENING && s_state != BEH_THINKING)
        s_was_paused = (s_state == BEH_PAUSED);
    s_listen_until_ms = now_ms() + 15000;
    enter_state_locked(BEH_LISTENING);
    xSemaphoreGive(s_mux);
}

void behavior_on_ai_start(void) {
    if (!s_mux) return;
    xSemaphoreTake(s_mux, portMAX_DELAY);
    /* A nested start (already THINKING/LISTENING) must not clobber the pause
       flag the outer call captured, or the night mode would be lost on done. */
    if (s_state != BEH_THINKING && s_state != BEH_LISTENING)
        s_was_paused = (s_state == BEH_PAUSED);
    s_think_until_ms = now_ms() + 30000;
    enter_state_locked(BEH_THINKING);
    xSemaphoreGive(s_mux);
}

void behavior_on_ai_done(void) {
    if (!s_mux) return;
    xSemaphoreTake(s_mux, portMAX_DELAY);
    if (s_was_paused && now_ms() < s_pause_until_ms) {
        enter_state_locked(BEH_PAUSED);
    } else if (s_state == BEH_THINKING || s_state == BEH_LISTENING) {
        enter_state_locked(BEH_IDLE_WANDER);
    }
    s_was_paused = false;
    xSemaphoreGive(s_mux);
}

void behavior_on_mood(uint8_t mood_id) {
    if (!s_mux) return;
    xSemaphoreTake(s_mux, portMAX_DELAY);
    bool in_ai_call = (s_state == BEH_THINKING || s_state == BEH_LISTENING);
    bool suppress   = (s_state == BEH_PAUSED) || (in_ai_call && s_was_paused);
    if (!suppress) {
        s_state          = BEH_IDLE_WANDER;
        s_state_enter_ms = now_ms();
        s_dwell_ms       = 9000;
        s_gaze_enter_ms  = now_ms();
        s_mood           = mood_id;
        s_last_idle_mood = mood_id;
    }
    xSemaphoreGive(s_mux);
}

void behavior_pause(uint32_t seconds) {
    if (!s_mux) return;
    xSemaphoreTake(s_mux, portMAX_DELAY);
    s_pause_until_ms = now_ms() + (int64_t)seconds * 1000LL;
    enter_state_locked(BEH_PAUSED);
    xSemaphoreGive(s_mux);
}

void behavior_resume(void) {
    if (!s_mux) return;
    xSemaphoreTake(s_mux, portMAX_DELAY);
    s_pause_until_ms = 0;
    enter_state_locked(BEH_IDLE_WANDER);
    xSemaphoreGive(s_mux);
}

behavior_state_t behavior_state(void) {
    if (!s_mux) return BEH_IDLE_WANDER;
    xSemaphoreTake(s_mux, portMAX_DELAY);
    behavior_state_t st = s_state;
    xSemaphoreGive(s_mux);
    return st;
}

const char *behavior_state_name(behavior_state_t s) {
    switch (s) {
        case BEH_IDLE_WANDER:    return "idle";
        case BEH_ATTENTION_TURN: return "attention";
        case BEH_LISTENING:      return "listening";
        case BEH_THINKING:       return "thinking";
        case BEH_PAUSED:         return "paused";
    }
    return "?";
}
