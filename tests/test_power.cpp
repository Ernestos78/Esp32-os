// SPDX-License-Identifier: GPL-3.0-or-later
// Host test for power.h: adaptive frame pacing, auto-dimming, brightness ceiling.
#include "power.h"
#include <cmath>
#include <cstdio>

static int gFail = 0, gCheck = 0;
#define CHECK(cond, msg) do { gCheck++; if (!(cond)) { printf("FAIL: %s (line %d)\n", msg, __LINE__); gFail++; } } while (0)

static void run_ms(power_state_t *p, int64_t from, int64_t to, bool sleepy) {
  for (int64_t t = from; t < to; t += 16) power_tick(p, t, sleepy, 0.016f);
}

int main() {
  power_state_t p;
  power_init(&p, 0);
  CHECK(p.dim == 1.0f, "boot at full brightness");
  CHECK(p.frame_interval_ms == 1000 / POWER_FPS_ACTIVE, "boot at 60 fps");
  CHECK(power_contrast(&p) >= 250, "boot contrast is high");

  // instant wake: no ramp
  p.dim = 0.1f;
  power_touch(&p, 5000);
  CHECK(p.dim == 1.0f, "touch restores full brightness instantly");
  CHECK(p.frame_interval_ms == 1000 / POWER_FPS_ACTIVE, "touch restores 60 fps");

  // pacing: 60 fps while reacting, 30 fps when idle
  power_tick(&p, 6000, false, 0.016f);
  CHECK(p.frame_interval_ms == 1000 / POWER_FPS_ACTIVE, "active -> 60 fps");
  power_tick(&p, 5000 + 9000, false, 0.016f);
  CHECK(p.frame_interval_ms == 1000 / POWER_FPS_IDLE, "idle 9 s -> 30 fps");
  power_tick(&p, 5000 + 9000, true, 0.016f);
  CHECK(p.frame_interval_ms == 1000 / POWER_FPS_SLEEPY, "sleepy -> 15 fps");

  // dimming after 20 s, deep fade when sleepy and alone
  power_state_t a;
  power_init(&a, 0);
  run_ms(&a, 0, 19000, false);
  CHECK(a.dim > 0.99f, "still bright at 19 s");
  run_ms(&a, 19000, 26000, false);
  CHECK(a.dim < 0.9f, "fades after 20 s");
  CHECK(a.dim >= 0.24f, "never dims below the idle floor");
  run_ms(&a, 26000, 40000, false);
  CHECK(a.dim < 0.30f && a.dim >= 0.24f, "settles at the idle level");

  power_state_t b;
  power_init(&b, 0);
  run_ms(&b, 0, 70000, true);
  CHECK(b.dim <= 0.12f, "sleepy + 60 s idle -> deep fade");
  CHECK(b.dim >= 0.08f, "never fully dark");
  CHECK(power_contrast(&b) >= 20, "contrast keeps a visible floor");

  // ramps are monotonic (no flicker) and bounded
  power_state_t c;
  power_init(&c, 0);
  float prev = c.dim;
  int mono = 1;
  for (int64_t t = 20000; t < 40000; t += 16) {
    power_tick(&c, t, false, 0.016f);
    if (c.dim > prev + 1e-6f) mono = 0;
    prev = c.dim;
  }
  CHECK(mono, "dimming ramp is monotonic");
  CHECK(c.dim >= 0.0f && c.dim <= 1.0f, "dim stays in range");

  // a touch wakes brightness but must still respect the user's ceiling
  {
    power_state_t t;
    power_init(&t, 0);
    power_set_ceiling(&t, 0.4f);
    t.dim = 0.08f;
    power_touch(&t, 1000);
    CHECK(t.dim <= 0.41f, "touch does not jump above the brightness ceiling");
  }

  // user ceiling caps both the target and the current level
  power_state_t d;
  power_init(&d, 0);
  power_set_ceiling(&d, 0.5f);
  CHECK(d.dim <= 0.5f, "ceiling applies immediately");
  for (int i = 0; i < 200; i++) power_tick(&d, 1000 + i * 16, false, 0.016f);
  CHECK(d.dim <= 0.51f, "ceiling caps the ramp");
  power_set_ceiling(&d, 5.0f);
  CHECK(d.ceiling <= 1.0f, "ceiling clamped to 1.0");
  power_set_ceiling(&d, -3.0f);
  CHECK(d.ceiling >= 0.08f, "ceiling clamped to the floor");

  // contrast mapping is monotonic and bounded
  power_state_t e;
  power_init(&e, 0);
  uint8_t prevC = 0;
  int cmono = 1;
  for (int i = 0; i <= 20; i++) {
    e.dim = (float)i / 20.0f;
    uint8_t v = power_contrast(&e);
    if (v < prevC) cmono = 0;
    prevC = v;
  }
  CHECK(cmono, "contrast monotonic in dim");
  CHECK(power_contrast(nullptr) > 200, "null-safe contrast");

  // clock going backwards (NTP step) must not produce a huge idle time
  power_state_t f;
  power_init(&f, 100000);
  power_tick(&f, 50000, false, 0.016f);
  CHECK(f.dim >= 0.99f, "negative idle time is treated as fresh activity");

  printf("\n-- test_power: %d checks, %d failures\n", gCheck, gFail);
  return gFail ? 1 : 0;
}
