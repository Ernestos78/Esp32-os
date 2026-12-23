// SPDX-License-Identifier: GPL-3.0-or-later
// Host test for audiodsp.h: soft clipping, DC blocker, AGC and the voice gate.
#include "audiodsp.h"
#include <cmath>
#include <cstdio>

static int gFail = 0, gCheck = 0;
#define CHECK(cond, msg) do { gCheck++; if (!(cond)) { printf("FAIL: %s (line %d)\n", msg, __LINE__); gFail++; } } while (0)

int main() {
  // soft clip: transparent in the linear zone, bounded at full scale, monotonic
  const int32_t lim = 30000;
  CHECK(ads_soft_clip(0, lim) == 0, "clip(0)");
  CHECK(ads_soft_clip(1000, lim) == 1000, "clip is linear for small signals");
  CHECK(ads_soft_clip(lim, lim) <= lim, "clip bounded at +lim");
  CHECK(ads_soft_clip(-lim, lim) >= -lim, "clip bounded at -lim");
  CHECK(ads_soft_clip(1 << 30, lim) <= lim, "clip saturates huge positive");
  CHECK(ads_soft_clip(-(1 << 30), lim) >= -lim, "clip saturates huge negative");
  int32_t prev = -1;
  int mono = 1;
  for (int32_t v = 0; v <= lim; v += 250) {
    int32_t o = ads_soft_clip(v, lim);
    if (o < prev) mono = 0;
    prev = o;
  }
  CHECK(mono, "clip is monotonic");
  // no discontinuity at the knee (a hard clamp would jump)
  int32_t a = ads_soft_clip(27000, lim), b = ads_soft_clip(27001, lim);
  CHECK(std::abs(a - b) <= 2, "clip has no step at the knee");
  // sign symmetry
  CHECK(std::abs(ads_soft_clip(15000, lim) + ads_soft_clip(-15000, lim)) <= 2, "clip symmetric");

  // DC blocker removes a constant offset
  int32_t st = 0, last = 0;
  for (int i = 0; i < 20000; i++) last = ads_dc_block(8000, &st);
  CHECK(std::abs(last) < 200, "dc blocker removes offset");
  CHECK(ads_dc_block(1234, nullptr) == 1234, "dc blocker tolerates NULL state");
  int32_t extreme = INT32_MAX;
  int32_t extremeOut = ads_dc_block(INT32_MIN, &extreme);   // must not overflow/UB
  CHECK(extreme >= INT32_MIN, "dc blocker stays in range for extreme input");
  CHECK(extremeOut < 0, "dc blocker output keeps the input sign at saturation");

  // EMA converges toward the input
  float e = 0.0f;
  for (int i = 0; i < 400; i++) e = ads_ema(e, 100.0f, 0.05f);
  CHECK(e > 99.0f && e <= 100.0f, "ema converges");
  CHECK(ads_ema(5.0f, 9.0f, 0.0f) == 5.0f, "ema alpha=0 holds");

  // AGC: raises quiet input, never below unity, never above max
  float g = 1.0f;
  for (int i = 0; i < 200; i++) g = ads_agc_gain(g, 500.0f, 9000.0f, 0.25f, 0.02f, 4.0f);
  CHECK(g > 2.0f && g <= 4.0f, "agc boosts quiet input");
  for (int i = 0; i < 600; i++) g = ads_agc_gain(g, 20000.0f, 9000.0f, 0.25f, 0.02f, 4.0f);
  CHECK(g >= 1.0f && g < 1.05f, "agc drops back to unity on loud input");
  float g2 = 1.0f;
  for (int i = 0; i < 50; i++) g2 = ads_agc_gain(g2, 1.0f, 9000.0f, 0.25f, 0.02f, 4.0f);
  CHECK(g2 <= 4.0f, "agc honours max gain");
  CHECK(ads_agc_gain(INFINITY, 500.0f, 9000.0f, 0.25f, 0.02f, 4.0f) <= 4.0f, "agc clamps infinite gain");

  // fade envelope
  CHECK(ads_fade(0, 25, 0) == 0.0f, "fade-in starts at 0");
  CHECK(ads_fade(25, 25, 0) == 1.0f, "fade-in ends at 1");
  CHECK(ads_fade(0, 25, 1) == 1.0f, "fade-out starts at 1");
  CHECK(ads_fade(25, 25, 1) == 0.0f, "fade-out ends at 0");
  CHECK(ads_fade(10, 0, 0) == 1.0f, "zero-length fade-in is unity");

  // voice gate
  CHECK(!ads_is_speech(300.0f, 400.0f, 2.8f, 220.0f), "noise does not trigger");
  CHECK(ads_is_speech(4000.0f, 400.0f, 2.8f, 220.0f), "speech triggers");

  printf("\n-- test_dsp: %d checks, %d failures\n", gCheck, gFail);
  return gFail ? 1 : 0;
}
