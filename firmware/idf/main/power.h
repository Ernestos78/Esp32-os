// SPDX-License-Identifier: GPL-3.0-or-later
// power.h — adaptive frame pacing and smooth auto-dimming.
//
// The panel is the only always-on consumer we control: instead of a fixed rate
// regardless of what the robot is doing, the UI loop asks this module for the
// next frame interval and the OLED contrast. Activity is reported through
// power_touch(); the ramps are exponential so dimming never steps visibly.
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <math.h>

#ifdef __cplusplus
extern "C" {
#endif

#define POWER_FPS_ACTIVE   60
#define POWER_FPS_IDLE     30
#define POWER_FPS_SLEEPY   15

#define POWER_DIM_AFTER_MS     20000   /* 20 s without input: start a gentle fade */
#define POWER_SLEEP_AFTER_MS   60000   /* sleepy pose and nobody around: deep fade */

typedef struct {
    int64_t  last_touch_ms;
    float    dim;              /* 1.0 = full brightness, >=0.08 = floor */
    float    ceiling;          /* user brightness cap (panel slider), 0.08..1.0 */
    bool     sleepy;
    uint32_t frame_interval_ms;
} power_state_t;

static inline float power_clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

static inline void power_init(power_state_t *p, int64_t now_ms) {
    if (!p) return;
    p->last_touch_ms     = now_ms;
    p->dim               = 1.0f;
    p->ceiling           = 1.0f;
    p->sleepy            = false;
    p->frame_interval_ms = 1000u / POWER_FPS_ACTIVE;
}

/* User brightness ceiling: 0..100 % from the panel becomes 0.08..1.0. */
static inline void power_set_ceiling(power_state_t *p, float c) {
    if (!p || !isfinite(c)) return;
    p->ceiling = power_clampf(c, 0.08f, 1.0f);
    if (p->dim > p->ceiling) p->dim = p->ceiling;
}

/* Any input (voice, touch, panel request, presence) restores full brightness
   in the same frame: waking must feel instant, never a ramp. */
static inline void power_touch(power_state_t *p, int64_t now_ms) {
    if (!p) return;
    p->last_touch_ms     = now_ms;
    p->dim               = (p->ceiling > 0.0f) ? p->ceiling : 1.0f;
    p->sleepy            = false;
    p->frame_interval_ms = 1000u / POWER_FPS_ACTIVE;
}

static inline void power_tick(power_state_t *p, int64_t now_ms, bool sleepy, float dt_s) {
    if (!p) return;
    p->sleepy = sleepy;

    int64_t idle = now_ms - p->last_touch_ms;
    if (idle < 0) idle = 0;

    /* frame pacing */
    if (sleepy)                p->frame_interval_ms = 1000u / POWER_FPS_SLEEPY;
    else if (idle > 8000)      p->frame_interval_ms = 1000u / POWER_FPS_IDLE;
    else                       p->frame_interval_ms = 1000u / POWER_FPS_ACTIVE;

    /* brightness target, capped by the user ceiling */
    float ceil = (p->ceiling > 0.0f) ? p->ceiling : 1.0f;
    float target = ceil;
    if (sleepy && idle > POWER_SLEEP_AFTER_MS)   target = 0.10f;
    else if (idle > POWER_DIM_AFTER_MS)          target = ceil * 0.25f;
    if (target > ceil) target = ceil;

    if (!isfinite(dt_s) || dt_s < 0.0f) dt_s = 0.0f;
    if (dt_s > 0.25f) dt_s = 0.25f;
    if (!isfinite(p->dim)) p->dim = ceil;

    /* ~0.6 s to fade down, ~0.25 s to come back (never a visible step) */
    float rate = (target < p->dim) ? 2.5f : 6.0f;
    float k    = 1.0f - expf(-dt_s * rate);
    p->dim += (target - p->dim) * k;
    p->dim = power_clampf(p->dim, 0.08f, 1.0f);
}

/* SSD1306/SH1106 contrast for the current dim level. Never fully off: the face
   fades in from a dark panel instead of popping. */
static inline uint8_t power_contrast(const power_state_t *p) {
    float d = (p && isfinite(p->dim)) ? power_clampf(p->dim, 0.0f, 1.0f) : 1.0f;
    int v = (int)(20.0f + d * 235.0f);
    if (v < 0) v = 0;
    if (v > 255) v = 255;
    return (uint8_t)v;
}

#ifdef __cplusplus
}
#endif
