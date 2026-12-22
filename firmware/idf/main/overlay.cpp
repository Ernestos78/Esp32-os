// SPDX-License-Identifier: GPL-3.0-or-later
#include "overlay.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "esp_timer.h"
#include <string.h>

static SemaphoreHandle_t s_mux = NULL;
static overlay_t s_q[OVL_CAPACITY];
static bool      s_used[OVL_CAPACITY];
static uint32_t  s_seq[OVL_CAPACITY];   /* global, monotonic: 0 means "never used" */
static uint32_t  s_next_seq = 1;

static inline int64_t now_ms(void) { return esp_timer_get_time() / 1000; }

void overlay_init(void) {
    if (!s_mux) s_mux = xSemaphoreCreateMutex();
    memset(s_used, 0, sizeof(s_used));
    memset(s_seq, 0, sizeof(s_seq));
    s_next_seq = 1;
}

bool overlay_push(overlay_prio_t prio, uint32_t ttl_ms, const char *text, uint8_t mood) {
    if (!text || !text[0]) return false;
    if (!s_mux) return false;
    xSemaphoreTake(s_mux, portMAX_DELAY);

    int slot = -1;
    for (int i = 0; i < OVL_CAPACITY; i++) if (!s_used[i]) { slot = i; break; }
    if (slot < 0) {
        uint32_t oldest = UINT32_MAX;
        for (int i = 0; i < OVL_CAPACITY; i++) {
            if (s_q[i].prio <= (uint8_t)prio && s_seq[i] < oldest) {
                oldest = s_seq[i]; slot = i;
            }
        }
        if (slot < 0) { xSemaphoreGive(s_mux); return false; }
    }

    overlay_t *e = &s_q[slot];
    memset(e, 0, sizeof(*e));
    size_t n = strlen(text);
    if (n >= OVL_TEXT_MAX) n = OVL_TEXT_MAX - 1;
    memcpy(e->text, text, n);
    e->text[n] = '\0';
    e->mood       = mood;
    e->prio       = (uint8_t)prio;
    e->created_ms = now_ms();
    e->ttl_ms     = ttl_ms;
    s_used[slot]  = true;
    s_seq[slot]   = s_next_seq++;
    if (s_next_seq == 0) s_next_seq = 1;
    xSemaphoreGive(s_mux);
    return true;
}

void overlay_clear_low(void) {
    if (!s_mux) return;
    xSemaphoreTake(s_mux, portMAX_DELAY);
    for (int i = 0; i < OVL_CAPACITY; i++) {
        if (s_used[i] && s_q[i].prio == OVL_LOW) s_used[i] = false;
    }
    xSemaphoreGive(s_mux);
}

void overlay_tick(void) {
    int64_t now = now_ms();
    if (!s_mux) return;
    xSemaphoreTake(s_mux, portMAX_DELAY);
    for (int i = 0; i < OVL_CAPACITY; i++) {
        if (s_used[i] && now - s_q[i].created_ms >= (int64_t)s_q[i].ttl_ms) {
            s_used[i] = false;
        }
    }
    xSemaphoreGive(s_mux);
}

bool overlay_pop_current(overlay_t *out) {
    if (!out || !s_mux) return false;
    xSemaphoreTake(s_mux, portMAX_DELAY);
    int best = -1;
    int best_prio = -1;          /* -1 so an OVL_LOW entry is never skipped */
    uint32_t best_seq = 0;
    for (int i = 0; i < OVL_CAPACITY; i++) {
        if (!s_used[i]) continue;
        if ((int)s_q[i].prio > best_prio ||
            ((int)s_q[i].prio == best_prio && (best < 0 || s_seq[i] > best_seq))) {
            best = i; best_prio = (int)s_q[i].prio; best_seq = s_seq[i];
        }
    }
    bool found = (best >= 0);
    if (found) {
        *out = s_q[best];
        s_used[best] = false;
    }
    xSemaphoreGive(s_mux);
    return found;
}
