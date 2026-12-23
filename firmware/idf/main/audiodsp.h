// SPDX-License-Identifier: GPL-3.0-or-later
// audiodsp.h — tiny, allocation-free DSP used by the I2S microphone path.
//
// The mic is a single MEMS capsule: no speaker, no amplifier, so the only
// artefacts we can remove are at capture time (DC steps at start, harsh clipping
// when the user speaks close to the board, level jumps between recordings).
// Everything here is integer or `static inline` float, safe to call per sample
// from the audio task and from the host tests.
#pragma once
#include <stdint.h>

/* Soft-knee limiter: fully transparent below 3/4 of full scale, then a C1
   curve that approaches `lim` instead of the hard clamp that produced audible
   crunch when the user spoke close to the board. */
static inline int32_t ads_soft_clip(int32_t v, int32_t lim) {
    if (lim <= 0) return 0;
    if (v > lim) v = lim;
    else if (v < -lim) v = -lim;
    int32_t t = (int32_t)((int64_t)lim * 3 / 4);   /* linear region            */
    int32_t a = (v < 0) ? -v : v;
    if (a <= t) return v;
    int32_t span = lim - t;
    int32_t q = a - t;
    int32_t y = t + (int32_t)((int64_t)span * q / (q + span));
    if (y > lim) y = lim;
    return (v < 0) ? -y : y;
}

/* One-pole DC blocker. `state` keeps the offset estimate in Q8 so the integer
   update cannot stall in a dead zone (a plain >>12 leaves up to 4096 LSB of
   offset behind and the microphone keeps a constant bias). alpha = 1/4096. */
static inline int32_t ads_dc_block(int32_t v, int32_t *state) {
    if (!state) return v;
    int32_t est = *state >> 8;
    int64_t next = (int64_t)*state + (((int64_t)v - est) >> 4);   /* 1/256 sample units */
    if (next > INT32_MAX) next = INT32_MAX;
    else if (next < INT32_MIN) next = INT32_MIN;
    *state = (int32_t)next;
    /* A saturated state plus a saturated sample must not wrap the result. */
    int64_t y = (int64_t)v - (*state >> 8);
    if (y > INT32_MAX) y = INT32_MAX;
    else if (y < INT32_MIN) y = INT32_MIN;
    return (int32_t)y;
}

/* Smoothed loudness for the MIC animation and the voice gate. */
static inline float ads_ema(float prev, float x, float a) {
    if (!(x == x)) return prev;               /* NaN sample: keep the old level */
    if (!(prev == prev)) return x;
    if (!(a > 0.0f)) return prev;             /* also catches NaN */
    if (a > 1.0f) a = 1.0f;
    return prev + (x - prev) * a;
}

/* Peak-following automatic gain: fast attack, slow release, 1x..max_gain. */
static inline float ads_agc_gain(float gain, float peak, float target, float attack, float release, float max_gain) {
    if (!(gain >= 1.0f)) gain = 1.0f;         /* also catches NaN */
    if (!(peak >= 1.0f)) peak = 1.0f;
    if (!(target > 0.0f) || !(max_gain >= 1.0f)) return gain;
    if (gain > max_gain) gain = max_gain;     /* also catches +inf */
    float want = target / peak;
    if (want > max_gain) want = max_gain;
    if (want < 1.0f) want = 1.0f;
    float a = (want < gain) ? attack : release;
    if (!(a > 0.0f)) a = 0.0f;
    if (a > 1.0f) a = 1.0f;
    float next = gain + (want - gain) * a;
    return (next == next) ? next : gain;
}

/* Click-free edge envelope: 0..1 ramp over `ms` (avoids the DC pop that the
   first block after i2s_channel_enable() used to produce). */
static inline float ads_fade(uint32_t elapsed_ms, uint32_t fade_ms, int invert) {
    if (fade_ms == 0u) return invert ? 0.0f : 1.0f;
    if (elapsed_ms >= fade_ms) return invert ? 0.0f : 1.0f;
    float t = (float)elapsed_ms / (float)fade_ms;
    return invert ? (1.0f - t) : t;
}

/* Voice activity gate shared by the recorder: true when the block is clearly
   above the adaptive noise floor (kept conservative so clicks do not trigger). */
static inline int ads_is_speech(float level, float noise_floor, float mult, float add) {
    return level > noise_floor * mult + add;
}
