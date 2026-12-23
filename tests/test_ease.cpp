// SPDX-License-Identifier: GPL-3.0-or-later
// Host test for ease.h: the motion primitives that replaced the linear lerps.
#include "ease.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>

static int gFail = 0, gCheck = 0;
#define CHECK(cond, msg) do { gCheck++; if (!(cond)) { printf("FAIL: %s (line %d)\n", msg, __LINE__); gFail++; } } while (0)
#define NEAR(a, b, eps, msg) do { double _a=(a), _b=(b); gCheck++; \
  if (fabs(_a-_b) > (eps)) { printf("FAIL: %s (%f vs %f, line %d)\n", msg, _a, _b, __LINE__); gFail++; } } while (0)

int main() {
  // smoothing factor: 0 at dt=0, monotonic, and frame-rate independent
  CHECK(ease::smooth(0.0f, 11.0f) == 0.0f, "smooth(0) == 0");
  CHECK(ease::smooth(1.0f, 0.0f) == 1.0f, "smooth(rate=0) == 1");
  float k1 = ease::smooth(0.016f, 11.0f), k2 = ease::smooth(0.032f, 11.0f);
  CHECK(k2 > k1 && k1 > 0.0f && k2 < 1.0f, "smooth grows with dt");

  // one second of exponential smoothing must land in the same place at any rate
  auto run = [](int fps) {
    float v = 0.0f;
    float dt = 1.0f / (float)fps;
    for (int i = 0; i < fps; i++) v += (1.0f - v) * ease::smooth(dt, 11.0f);
    return v;
  };
  NEAR(run(60), run(15), 0.02, "smoothing is frame-rate independent");

  // cubic ease-in-out
  NEAR(ease::cubic_in_out(0.0f), 0.0f, 1e-6, "cubic(0)");
  NEAR(ease::cubic_in_out(0.5f), 0.5f, 1e-6, "cubic(0.5)");
  NEAR(ease::cubic_in_out(1.0f), 1.0f, 1e-6, "cubic(1)");
  NEAR(ease::cubic_in_out(0.25f) + ease::cubic_in_out(0.75f), 1.0f, 1e-5, "cubic symmetric");
  CHECK(ease::cubic_in_out(0.2f) < 0.2f, "cubic eases in");
  CHECK(ease::cubic_in_out(0.8f) > 0.8f, "cubic eases out");

  // fixed-point ramp matches the float one within 1 LSB-ish
  for (uint32_t t = 0; t <= 65535; t += 971) {
    float f = ease::cubic_in_out((float)t / 65535.0f);
    float q = (float)ease::cubic_in_out_q16((uint16_t)t) / 65535.0f;
    NEAR(q, f, 0.02, "q16 ramp matches float");
  }

  // spring settles on the target and never runs away
  ease::Spring sp;
  for (int i = 0; i < 600; i++) sp.step(1.0f, 0.016f);
  NEAR(sp.x, 1.0f, 0.02, "spring settles");
  CHECK(fabsf(sp.v) < 0.5f, "spring stops moving");
  ease::Spring huge;
  for (int i = 0; i < 100; i++) huge.step(1.0f, 5.0f);   // absurd dt must not explode
  CHECK(std::isfinite(huge.x) && fabsf(huge.x) < 10.0f, "spring clamps long dt");
  ease::Spring nan;
  nan.reset(0.5f);
  CHECK(nan.step(NAN, 0.016f) == 0.5f && std::isfinite(nan.x), "spring ignores NaN target");
  CHECK(std::isfinite(ease::cubic_in_out(NAN)), "cubic handles NaN");

  // blink envelope: closed at the hold, open at both ends
  NEAR(ease::blink_envelope(0, 90, 40, 150), 0.0f, 1e-6, "blink starts open");
  NEAR(ease::blink_envelope(90 + 20, 90, 40, 150), 1.0f, 1e-6, "blink holds closed");
  NEAR(ease::blink_envelope(90 + 40 + 150, 90, 40, 150), 0.0f, 1e-6, "blink reopens");
  CHECK(ease::blink_envelope(45, 90, 40, 150) > 0.0f && ease::blink_envelope(45, 90, 40, 150) < 1.0f,
        "blink closes gradually");

  // chase is velocity limited in both directions
  NEAR(ease::chase(0.0f, 1.0f, 2.0f, 0.05f), 0.1f, 1e-6, "chase moves at vmax");
  NEAR(ease::chase(0.0f, -1.0f, 2.0f, 0.05f), -0.1f, 1e-6, "chase neg direction");
  NEAR(ease::chase(0.95f, 1.0f, 2.0f, 0.05f), 1.0f, 1e-6, "chase clamps at goal");
  NEAR(ease::chase(0.4f, NAN, 2.0f, 0.05f), 0.4f, 1e-6, "chase ignores NaN target");
  NEAR(ease::chase(NAN, 0.4f, 2.0f, 0.05f), 0.4f, 1e-6, "chase recovers NaN state");

  ease::Spring spring;
  spring.x = NAN;
  spring.step(1.0f, 0.016f);
  CHECK(std::isfinite(spring.x) && std::isfinite(spring.v), "spring recovers NaN state");

  CHECK(ease::clampi(5, 0, 3) == 3 && ease::clampi(-5, 0, 3) == 0, "clampi");
  NEAR(ease::clampf(2.0f, 0.0f, 1.0f), 1.0f, 1e-6, "clampf");

  printf("\n-- test_ease: %d checks, %d failures\n", gCheck, gFail);
  return gFail ? 1 : 0;
}
