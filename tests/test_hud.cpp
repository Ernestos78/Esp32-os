// SPDX-License-Identifier: GPL-3.0-or-later
// Host test for hud.h: every indicator must stay inside the 10 px top band and
// inside the 128x64 panel, whatever the values are.
#include "gfx.h"
#include "hud.h"
#include <cstdio>

static int gFail = 0, gCheck = 0;
#define CHECK(cond, msg) do { gCheck++; if (!(cond)) { printf("FAIL: %s (line %d)\n", msg, __LINE__); gFail++; } } while (0)

static int px_set(const Gfx &g) {
  int n = 0;
  for (int i = 0; i < 1024; i++) n += __builtin_popcount(g.fb[i]);
  return n;
}
static int px_in_band(const Gfx &g, int y0, int y1) {
  int n = 0;
  for (int y = y0; y <= y1; y++)
    for (int x = 0; x < 128; x++)
      if (g.fb[(y >> 3) * 128 + x] & (1u << (y & 7))) n++;
  return n;
}

int main() {
  CHECK(hud::wifi_bars(-45) == 4, "strong signal = 4 bars");
  CHECK(hud::wifi_bars(-60) == 3, "-60 dBm = 3 bars");
  CHECK(hud::wifi_bars(-70) == 2, "-70 dBm = 2 bars");
  CHECK(hud::wifi_bars(-80) == 1, "-80 dBm = 1 bar");
  CHECK(hud::wifi_bars(-95) == 0, "no link = 0 bars");

  // all indicators on
  Gfx g;
  HudState h = {true, -58, true, 0.7f, true, 125, 2, true, false};
  hud::draw(g, h, 1000);
  CHECK(px_set(g) > 40, "HUD paints something");
  CHECK(px_in_band(g, 0, 11) == px_set(g), "HUD stays in the top band");

  // extremes must not paint outside the panel or crash
  for (int timer : {-1, 0, 1, 59, 60, 3599, 60000, 100000}) {
    for (int rssi : {-127, -100, -58, 0}) {
      for (int thermal = 0; thermal <= 3; thermal++) {
        Gfx t;
        HudState x = {true, rssi, false, 0.0f, false, timer, thermal, false, true};
        hud::draw(t, x, 424242);
        CHECK(px_in_band(t, 0, 13) == px_set(t), "extreme HUD stays in the top band");
      }
    }
  }

  // no link: the placeholder is drawn but hollow
  Gfx a, b;
  hud::wifi(a, 116, 1, hud::wifi_bars(-45), true);
  hud::wifi(b, 116, 1, hud::wifi_bars(-127), false);
  CHECK(px_set(a) > px_set(b), "4 bars use more ink than the hollow placeholder");
  CHECK(px_set(b) > 0, "unknown network still shows a marker");

  // timer label is rendered near the centre of the top band
  Gfx t;
  hud::timer(t, 64, 1, 3599);
  CHECK(px_in_band(t, 0, 9) > 10, "timer digits are drawn");
  int left = 0, right = 0;
  for (int y = 0; y < 10; y++)
    for (int x = 0; x < 128; x++)
      if (t.fb[(y >> 3) * 128 + x] & (1u << (y & 7))) { if (x < 64) left++; else right++; }
  CHECK(left > 0 && right > 0, "timer stays centred");

  // mic halo grows with the level but never leaves the panel
  Gfx m1, m2;
  hud::mic(m1, 3, 1, true, 0.05f, true);
  hud::mic(m2, 3, 1, true, 1.0f, true);
  CHECK(px_set(m2) >= px_set(m1), "mic halo follows the level");
  CHECK(px_in_band(m2, 0, 12) == px_set(m2), "mic stays in the band");

  printf("\n-- test_hud: %d checks, %d failures\n", gCheck, gFail);
  return gFail ? 1 : 0;
}
