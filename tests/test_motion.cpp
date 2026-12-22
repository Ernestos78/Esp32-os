// SPDX-License-Identifier: GPL-3.0-or-later
// Host test for the eye engine: frame-rate independent motion, blink envelope,
// idle life and the speaking nod, plus compact-mode layout.
#include "gfx.h"
#include "eyes.h"
#include <cmath>
#include <cstdio>

static int gFail = 0, gCheck = 0;
#define CHECK(cond, msg) do { gCheck++; if (!(cond)) { printf("FAIL: %s (line %d)\n", msg, __LINE__); gFail++; } } while (0)

static int ink(const Gfx &g) {
  int n = 0;
  for (int i = 0; i < 1024; i++) n += __builtin_popcount(g.fb[i]);
  return n;
}
static int ink_from_row(const Gfx &g, int y0) {
  int n = 0;
  for (int y = y0; y < 64; y++)
    for (int x = 0; x < 128; x++)
      if (g.fb[(y >> 3) * 128 + x] & (1u << (y & 7))) n++;
  return n;
}

int main() {
  // ---- frame-rate independence: 1 s of the same transition at 60 and 12 fps
  Gfx g60, g12;
  Eyes<Gfx> a(g60, 7), b(g12, 7);
  a.setExpression(Expr::HAPPY);
  b.setExpression(Expr::HAPPY);
  for (uint32_t t = 1000; t <= 2000; t += 16) { a.tick(t); }
  for (uint32_t t = 1000; t <= 2000; t += 80) { b.tick(t); }
  a.render();
  b.render();
  int i60 = ink(g60), i12 = ink(g12);
  CHECK(i60 > 100 && i12 > 100, "both rates draw a face");
  double rel = fabs((double)i60 - (double)i12) / (double)(i60 > i12 ? i60 : i12);
  CHECK(rel < 0.10, "pose converges to the same shape at any frame rate");

  // ---- every expression renders, and the mouth stays off the subtitle rows
  Gfx g;
  Eyes<Gfx> c(g, 7);
  const Expr all[] = {Expr::NEUTRAL, Expr::HAPPY, Expr::SAD, Expr::THINK, Expr::ANGRY,
                      Expr::SLEEPY, Expr::LOVE, Expr::SURPRISED, Expr::WINK, Expr::COOL,
                      Expr::DIZZY, Expr::SHY, Expr::EXCITED, Expr::PARTY, Expr::CYBER};
  for (Expr e : all) {
    c.setExpression(e);
    for (uint32_t t = 2000; t < 3000; t += 16) { c.tick(t); c.render(); }
    CHECK(ink(g) > 50, "expression draws a face");
  }

  c.setCompact(true);
  for (uint32_t t = 3000; t < 3200; t += 16) { c.tick(t); c.render(); }
  CHECK(ink_from_row(g, 47) == 0, "compact mode leaves the subtitle rows free");

  // ---- speaking: the face animates while talking
  Gfx sg;
  Eyes<Gfx> s(sg, 7);
  s.setExpression(Expr::NEUTRAL);
  s.setSpeaking(true);
  s.setTalkLevel(0.8f);
  for (uint32_t t = 5000; t < 5040; t += 16) { s.tick(t); s.render(); }
  unsigned sig1 = 0;
  for (int i = 0; i < 1024; i++) sig1 += sg.fb[i] * (unsigned)(i + 1);
  for (uint32_t t = 5100; t < 5140; t += 16) { s.tick(t); s.render(); }
  unsigned sig2 = 0;
  for (int i = 0; i < 1024; i++) sig2 += sg.fb[i] * (unsigned)(i + 1);
  CHECK(sig1 != sig2, "speaking animates the face");
  s.setSpeaking(false);

  // ---- blinking: over 6 s the frame must visibly change and recover
  Gfx bg;
  Eyes<Gfx> bl(bg, 7);
  bl.setExpression(Expr::NEUTRAL);
  int lo = 1 << 20, hi = 0;
  for (uint32_t t = 7000; t < 13000; t += 16) {
    bl.tick(t);
    bl.render();
    int n = ink(bg);
    if (n < lo) lo = n;
    if (n > hi) hi = n;
  }
  CHECK(hi > lo, "blinking changes the frame");
  CHECK(hi - lo > 40, "blink is visible, not a 1-pixel blip");

  // ---- gaze requests stay inside the eye travel range
  Gfx zg;
  Eyes<Gfx> z(zg, 7);
  z.lookAt(50.0f, -50.0f);          // absurd input must be clamped
  for (uint32_t t = 8000; t < 8600; t += 16) { z.tick(t); z.render(); }
  CHECK(ink(zg) > 50, "clamped gaze still renders");
  int leftInk = 0, rightInk = 0;
  for (int y = 0; y < 64; y++)
    for (int x = 0; x < 128; x++)
      if (zg.fb[(y >> 3) * 128 + x] & (1u << (y & 7))) { if (x < 64) leftInk++; else rightInk++; }
  CHECK(leftInk > 0 && rightInk > 0, "both eyes stay on screen");

  printf("\n-- test_motion: %d checks, %d failures\n", gCheck, gFail);
  return gFail ? 1 : 0;
}
