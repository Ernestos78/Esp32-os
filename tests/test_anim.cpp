// SPDX-License-Identifier: GPL-3.0-or-later
// Host test for the animation pack: every animation is played to the end on a
// bounds-checking framebuffer (no pixel may leave 128x64), the text triggers map
// to the right events, and the smoothness rules hold (a repeated loop keeps its
// clock, a fixed-length one fades instead of being cut).
#include "anim_pack.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>

struct FB {
  unsigned char b[128 * 64]; int c = 1; long oob = 0;
  void clear() { memset(b, 0, sizeof b); }
  void color(int v) { c = v; }
  void px(int x, int y) { if (x < 0 || x >= 128 || y < 0 || y >= 64) { oob++; return; } b[y * 128 + x] = (unsigned char)c; }
  void line(int x0, int y0, int x1, int y1) {
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1, dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1, e = dx + dy;
    for (;;) { px(x0, y0); if (x0 == x1 && y0 == y1) break; int e2 = 2 * e; if (e2 >= dy) { e += dy; x0 += sx; } if (e2 <= dx) { e += dx; y0 += sy; } }
  }
  void box(int x, int y, int w, int h) { for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) px(x + i, y + j); }
  void disc(int cx, int cy, int r) { for (int j = -r; j <= r; j++) for (int i = -r; i <= r; i++) if (i * i + j * j <= r * r) px(cx + i, cy + j); }
  void tri(int x0, int y0, int x1, int y1, int x2, int y2) {
    int minx = std::min(x0, std::min(x1, x2)), maxx = std::max(x0, std::max(x1, x2));
    int miny = std::min(y0, std::min(y1, y2)), maxy = std::max(y0, std::max(y1, y2));
    auto E = [](int ax, int ay, int bx, int by, int x, int y) { return (x - ax) * (by - ay) - (y - ay) * (bx - ax); };
    for (int y = miny; y <= maxy; y++)
      for (int x = minx; x <= maxx; x++) {
        int a = E(x0, y0, x1, y1, x, y), bb = E(x1, y1, x2, y2, x, y), d = E(x2, y2, x0, y0, x, y);
        if ((a >= 0 && bb >= 0 && d >= 0) || (a <= 0 && bb <= 0 && d <= 0)) px(x, y);
      }
  }
  int ink() const { int n = 0; for (int i = 0; i < 128 * 64; i++) n += b[i] != 0; return n; }
};

static int fails = 0, checks = 0;
#define CHECK(c) do { checks++; if (!(c)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

int main() {
  // ---- text triggers -------------------------------------------------------
  CHECK(animEventFromText("ploua afara tare") == EV_RAIN);
  CHECK(animEventFromText("e ploaie") == EV_RAIN);
  CHECK(animEventFromText("salut, ce faci") == EV_WAVE);
  CHECK(animEventFromText("buna seara") == EV_WAVE);
  CHECK(animEventFromText("buna dimineata") == EV_WAKE);   // the longer phrase still wins
  CHECK(animEventFromText("te iubesc mult") == EV_PRAISE);
  CHECK(animEventFromText("trezeste pc") == EV_NONE);
  CHECK(animIdFromName("rain") == AN_RAIN);
  CHECK(animIdFromName("wave") == AN_WAVE);
  CHECK(animIdFromName("countdown") == AN_COUNTDOWN);

  // ---- every animation renders inside the screen --------------------------
  FB fb;
  Anim<FB> an(fb);
  for (int id = 0; id < AN_COUNT; id++) {
    int a = 0, b = 0;
    if (id == AN_CLOCK) { a = 9; b = 41; }
    if (id == AN_COUNTDOWN) a = 2;
    fb.clear();
    CHECK(an.start((AnimId)id, a, b));
    long oob0 = fb.oob;
    uint32_t ms = 1000;
    an.tick(ms);
    int dur = ANIM_INFO[id].durMs;
    int total = dur ? dur + 400 : 2000;
    bool inkSeen = false;
    for (int t = 0; t < total; t += 25) {
      ms += 25;
      an.tick(ms);
      if (!an.active()) break;
      an.render();
      if (fb.ink() > 0) inkSeen = true;
    }
    CHECK(fb.oob == oob0);                       // nothing painted off-screen
    if (id != AN_SLEEP) CHECK(inkSeen);          // SLEEP legitimately ends black
    if (dur > 0) CHECK(!an.active());            // fixed-length ones do finish
    an.stop();
    for (int t = 0; t < 300; t += 25) { ms += 25; an.tick(ms); }
  }
  CHECK(!an.active());

  // ---- EV_COUNTDOWN shows a digit ----------------------------------------
  fb.clear();
  CHECK(an.trigger(EV_COUNTDOWN, 3, 0));
  an.tick(1000); an.tick(1080);
  an.render();
  CHECK(fb.ink() > 40);                          // the big digit is drawn

  // ---- a repeated loop keeps its clock (no jump back to frame 0) ----------
  {
    FB f5, f6, f7;
    Anim<FB> p(f5), q(f6), r(f7);
    uint32_t m1 = 0, m2 = 0, m3 = 0;
    p.start(AN_MIC); p.tick(m1);
    q.start(AN_MIC); q.tick(m2);
    for (int t = 0; t < 1000; t += 25) { m1 += 25; p.tick(m1); m2 += 25; q.tick(m2); }
    q.start(AN_MIC);                             // same id, same params: keeps the clock
    m1 += 25; p.tick(m1);
    m2 += 25; q.tick(m2);
    p.render(); q.render();
    CHECK(memcmp(f5.b, f6.b, sizeof f5.b) == 0);  // identical picture at 1025 ms

    r.start(AN_MIC); r.tick(m3);                 // a real restart would look like frame 0
    m3 += 25; r.tick(m3);
    r.render();
    CHECK(memcmp(f5.b, f7.b, sizeof f5.b) != 0);
  }
  // ...but a different variant of the same animation does restart
  {
    FB f3; Anim<FB> x(f3);
    uint32_t ms = 7000;
    x.start(AN_WIFI, 0); x.tick(ms);
    for (int t = 0; t < 500; t += 25) { ms += 25; x.tick(ms); }
    x.start(AN_WIFI, 1);                         // "connected" variant: 1.6 s from now
    for (int t = 0; t < 1200; t += 25) { ms += 25; x.tick(ms); }
    CHECK(x.active());
    for (int t = 0; t < 600; t += 25) { ms += 25; x.tick(ms); }
    CHECK(!x.active());
  }

  // ---- a fixed-length animation fades out instead of being cut -----------
  {
    FB f4; Anim<FB> x(f4);
    uint32_t ms = 9000;
    x.start(AN_PING);                            // 1.0 s
    x.tick(ms);
    for (int t = 0; t < 1000; t += 25) { ms += 25; x.tick(ms); }
    CHECK(x.active());                           // outro blink still running
    for (int t = 0; t < 200; t += 25) { ms += 25; x.tick(ms); }
    CHECK(!x.active());
  }

  // ---- the ringing alarm keeps its animation while the robot listens -------
  {
    FB f5; Anim<FB> x(f5);
    uint32_t ms = 33000;
    x.start(AN_ALARM, 1);                        // looping alarm
    keepAlarmAnim(x, true);
    CHECK(x.id() == AN_ALARM);
    x.trigger(EV_WAKEWORD);                      // wake word during the alarm
    CHECK(x.id() == AN_PING);
    keepAlarmAnim(x, true);
    CHECK(x.id() == AN_ALARM);
    x.start(AN_MIC);                             // listening during the alarm
    keepAlarmAnim(x, true);
    CHECK(x.id() == AN_ALARM);
    x.start(AN_MIC);                             // stopped alarm: leave listening alone
    keepAlarmAnim(x, false);
    CHECK(x.id() == AN_MIC);
    x.tick(ms);
    ms += 25; x.tick(ms);
  }

  printf("\n-- test_anim: %d checks, %d failures\n", checks, fails);
  return fails ? 1 : 0;
}
