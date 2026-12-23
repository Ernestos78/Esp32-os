// SPDX-License-Identifier: GPL-3.0-or-later
// hud.h — minimal flagship HUD for the 128x64 panel.
//
// The eyes own the middle of the screen (y 12..46) and the subtitle the bottom
// rows (y 47..63), so every HUD element lives on the 10 px top band and is
// clipped by Gfx::px(). Icons are drawn with the same primitives as the face, so
// they stay crisp at 1 bpp and never need a bitmap in RAM.
#pragma once
#include <stdint.h>

struct HudState {
  bool  wifi_known;
  int   rssi;              // dBm, -127 when unknown
  bool  mic_on;            // microphone actively recording
  float mic_level;         // 0..1 smoothed loudness
  bool  listening;         // waiting for speech
  int32_t timer_left_s;    // <0 = no timer
  int   thermal;           // thermal_state() 0..3
  bool  busy;              // waiting for the cloud
  bool  away;              // nobody in front of the camera
};

namespace hud {

inline int wifi_bars(int rssi) {
  if (rssi >= -55) return 4;
  if (rssi >= -65) return 3;
  if (rssi >= -75) return 2;
  if (rssi >= -88) return 1;
  return 0;
}

template <typename G>
inline void wifi(G &g, int x, int y, int bars, bool known) {
  g.color(1);
  for (int i = 0; i < 4; i++) {
    int h = 2 + i * 2;                       // 2,4,6,8 px tall
    int bx = x + i * 3;
    int by = y + 8 - h;
    if (!known) {                            // hollow = no link
      for (int k = 0; k < h; k++) { g.px(bx, by + k); }
    } else if (i < bars) {
      for (int k = 0; k < h; k++) { g.px(bx, by + k); g.px(bx + 1, by + k); }
    } else {
      for (int k = 0; k < h; k++) { g.px(bx, by + k); }
    }
  }
}

/* Outline capsule + stem + a 3-segment level bar. Drawn hollow on purpose: at
   1 bpp a filled 4x6 blob reads as a smudge, the outline reads as a microphone. */
template <typename G>
inline void mic(G &g, int x, int y, bool on, float level, bool listening) {
  if (!(level >= 0.0f)) level = 0.0f;        /* also catches NaN */
  else if (level > 1.0f) level = 1.0f;
  g.color(1);
  g.line(x + 1, y, x + 2, y);                // capsule top
  g.line(x + 1, y + 5, x + 2, y + 5);        // capsule bottom
  g.line(x, y + 1, x, y + 4);                // capsule sides
  g.line(x + 3, y + 1, x + 3, y + 4);
  g.line(x + 1, y + 6, x + 3, y + 6);        // yoke
  g.px(x + 2, y + 7);                        // stem

  if (level > 0.02f || on) {
    int lit = (int)(level * 3.0f + 0.5f);
    if (lit > 3) lit = 3;
    if (lit < 1 && (on || listening)) lit = 1;
    for (int i = 0; i < 3; i++) {            // level bar right of the capsule
      int by = y + 5 - i * 2;
      if (i < lit) { g.px(x + 5, by); g.px(x + 6, by); }
      else         { g.px(x + 5, by); }
    }
  }
}

template <typename G>
inline void timer(G &g, int cx, int y, int32_t secs) {
  if (secs < 0) return;
  char b[8];
  int m = (int)(secs / 60), s = (int)(secs % 60);
  if (m > 99) { m = 99; s = 59; }
  b[0] = (char)('0' + m / 10);
  b[1] = (char)('0' + m % 10);
  b[2] = ':';
  b[3] = (char)('0' + s / 10);
  b[4] = (char)('0' + s % 10);
  b[5] = '\0';
  int w = 5 * 6 - 1;
  int x = cx - w / 2;
  g.color(1);
  g.text(x, y, b);
}

template <typename G>
inline void thermometer(G &g, int x, int y, int state) {
  if (state <= 0) return;
  g.color(1);
  g.rbox(x, y, 3, 8, 1);
  g.disc(x + 1, y + 8, 2);
  if (state >= 2) {                          // limit/critical: exclamation
    g.px(x + 1, y + 2);
    g.px(x + 1, y + 4);
  }
}

template <typename G>
inline void busy_dots(G &g, int cx, int y, uint32_t t_ms) {
  int phase = (int)((t_ms / 220u) % 3u);
  for (int i = 0; i < 3; i++) {
    int x = cx - 6 + i * 6;
    if (i == phase) { g.color(1); g.disc(x, y, 2); }
    else { g.color(1); g.px(x, y); g.px(x + 1, y); }
  }
}

template <typename G>
inline void draw(G &g, const HudState &h, uint32_t t_ms) {
  g.color(1);
  mic(g, 3, 1, h.mic_on, h.mic_level, h.listening);
  wifi(g, 116, 1, wifi_bars(h.rssi), h.wifi_known && h.rssi < 0);
  if (h.timer_left_s >= 0) timer(g, 64, 0, h.timer_left_s);   /* row 0: never touches the eyes */
  if (h.thermal > 0) thermometer(g, 106, 1, h.thermal);
  if (h.busy && h.timer_left_s < 0) busy_dots(g, 64, 4, t_ms);
  if (h.away) {                              // sleeping Zzz on the right
    g.color(1);
    int o = (int)((t_ms / 700u) % 3u);
    g.px(100 + o, 4 + o);
    g.px(102 + o, 4 + o);
    g.px(101 + o, 5 + o);
    g.px(100 + o, 6 + o);
    g.px(102 + o, 6 + o);
  }
}

}  // namespace hud
