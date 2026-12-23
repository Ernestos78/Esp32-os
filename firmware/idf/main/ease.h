// SPDX-License-Identifier: GPL-3.0-or-later
// ease.h — motion helpers shared by the eye engine, the HUD and the panel.
// Everything is delta-time based so a 15 fps sleepy frame and a 60 fps active
// frame describe the same motion; no allocation, no libm tables at runtime
// except the fixed-point ramps that live in flash.
#pragma once
#include <stdint.h>
#include <math.h>

namespace ease {

inline float clampf(float v, float lo, float hi) {
  if (!isfinite(v)) return lo;   // NaN must not leak into geometry/motion
  return v < lo ? lo : (v > hi ? hi : v);
}
inline int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

// Frame-rate independent exponential smoothing factor for a first-order filter
// with time constant 1/rate seconds. lerp(a, b, smooth(dt, rate)) == exp blend.
inline float smooth(float dt, float rate) {
  if (!isfinite(dt) || dt <= 0.0f) return 0.0f;
  if (!isfinite(rate) || rate <= 0.0f) return 1.0f;
  float k = 1.0f - expf(-dt * rate);
  return clampf(k, 0.0f, 1.0f);
}

inline float lerp(float a, float b, float t) { return a + (b - a) * t; }

// Smooth 0..1 ease-in-out (Cubic). f(0)=0, f(1)=1, symmetric around 0.5.
inline float cubic_in_out(float t) {
  if (!isfinite(t)) return 0.0f;
  t = clampf(t, 0.0f, 1.0f);
  if (t < 0.5f) return 4.0f * t * t * t;
  float u = -2.0f * t + 2.0f;
  return 1.0f - (u * u * u) * 0.5f;
}

// Fixed-point (Q16) version: 0..65535 in, 0..65535 out. No float, no libm.
inline uint16_t cubic_in_out_q16(uint16_t t) {
  if (t < 32768u) {
    uint32_t x = t;                       // 0..0.5 in Q16
    uint32_t y = (uint32_t)((uint64_t)4u * x * x * x >> 32);
    return (uint16_t)(y > 65535u ? 65535u : y);
  }
  uint32_t u = (uint32_t)(65536u - t);    // mirror
  uint32_t y = (uint32_t)((uint64_t)4u * u * u * u >> 32);
  uint32_t out = 65535u - (y > 65535u ? 65535u : y);
  return (uint16_t)out;
}

// Critically damped spring with a hint of overshoot: natural expression/blink
// transitions instead of a mechanical lerp. k ~ stiffness, d ~ damping.
struct Spring {
  float x = 0.0f;
  float v = 0.0f;

  void reset(float value) { x = value; v = 0.0f; }

  /* Semi-implicit Euler with 1/240 s substeps: explicit Euler diverges for
     k=140/d=16 as soon as a frame takes ~60 ms, which is exactly what happens
     when TLS blocks the UI task. Sub-stepping makes any dt stable. */
  float step(float target, float dt, float k = 140.0f, float d = 16.0f) {
    if (!isfinite(x) || !isfinite(v)) { x = 0.0f; v = 0.0f; }
    if (!isfinite(target) || !isfinite(dt) || !isfinite(k) || !isfinite(d)) return x;
    if (dt <= 0.0f) return x;
    if (dt > 0.1f) dt = 0.1f;             // a long stall must not teleport the spring
    const float h = 1.0f / 240.0f;
    float t = dt;
    while (t > 0.0f) {
      float s = (t > h) ? h : t;
      float a = (target - x) * k - v * d;
      v += a * s;
      x += v * s;
      t -= s;
    }
    return x;
  }
};

// Asymmetric eyelid envelope: fast close, short hold, slower open.
inline float blink_envelope(uint32_t elapsed_ms, uint32_t close_ms, uint32_t hold_ms, uint32_t open_ms) {
  if (elapsed_ms < close_ms) {
    if (close_ms == 0u) return 1.0f;
    return cubic_in_out((float)elapsed_ms / (float)close_ms);
  }
  elapsed_ms -= close_ms;
  if (elapsed_ms < hold_ms) return 1.0f;
  elapsed_ms -= hold_ms;
  if (elapsed_ms < open_ms) {
    if (open_ms == 0u) return 0.0f;
    return 1.0f - cubic_in_out((float)elapsed_ms / (float)open_ms);
  }
  return 0.0f;
}

// Velocity-limited chase: moves `cur` toward `target` by at most vmax*dt.
inline float chase(float cur, float target, float vmax, float dt) {
  if (!isfinite(target)) return isfinite(cur) ? cur : 0.0f;
  if (!isfinite(cur)) return target;
  if (!isfinite(vmax) || !isfinite(dt) || vmax <= 0.0f || dt <= 0.0f) return cur;
  float d = target - cur;
  float step = vmax * dt;
  if (d > step) d = step;
  else if (d < -step) d = -step;
  return cur + d;
}

}  // namespace ease
