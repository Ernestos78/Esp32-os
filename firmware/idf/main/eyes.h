// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdint.h>
#include <string.h>
#include <strings.h>
#include <math.h>
#include <stdlib.h>
#include <algorithm>
#include "ease.h"

enum class Expr : uint8_t {
  NEUTRAL = 0,
  HAPPY,
  SAD,
  THINK,
  ANGRY,
  SLEEPY,
  LOVE,
  SURPRISED,
  WINK,
  COOL,
  DIZZY,
  SHY,
  EXCITED,
  PARTY,
  CYBER
};

inline Expr exprFromName(const char *name) {
  if (!name || !name[0]) return Expr::NEUTRAL;
  if (strcasecmp(name, "happy") == 0)     return Expr::HAPPY;
  if (strcasecmp(name, "sad") == 0)       return Expr::SAD;
  if (strcasecmp(name, "think") == 0)     return Expr::THINK;
  if (strcasecmp(name, "angry") == 0)     return Expr::ANGRY;
  if (strcasecmp(name, "sleepy") == 0)    return Expr::SLEEPY;
  if (strcasecmp(name, "love") == 0)      return Expr::LOVE;
  if (strcasecmp(name, "surprised") == 0) return Expr::SURPRISED;
  if (strcasecmp(name, "wink") == 0)      return Expr::WINK;
  if (strcasecmp(name, "cool") == 0)      return Expr::COOL;
  if (strcasecmp(name, "dizzy") == 0)     return Expr::DIZZY;
  if (strcasecmp(name, "shy") == 0)       return Expr::SHY;
  if (strcasecmp(name, "excited") == 0)   return Expr::EXCITED;
  if (strcasecmp(name, "party") == 0)     return Expr::PARTY;
  if (strcasecmp(name, "cyber") == 0)     return Expr::CYBER;
  return Expr::NEUTRAL;
}

template <typename G>
class Eyes {
public:
  explicit Eyes(G &gfx, int defaultRadius = 7) : g_(gfx), defaultR_(defaultRadius) {
    applyTarget(Expr::NEUTRAL, cur_);
    applyTarget(Expr::NEUTRAL, tgt_);
  }

  void setExpression(Expr e) {
    if (e != expr_) {
      expr_ = e;
      if (e == Expr::HAPPY || e == Expr::EXCITED || e == Expr::PARTY) {
        bounce_ = 1.0f;
      }
    }
  }

  void setCompact(bool compact) { compact_ = compact; }
  void setUserCompact(bool compact) { userCompact_ = compact; }
  void setListening(bool listen) { listening_ = listen; }
  void setSparkles(bool on) { spark_ = on; }
  void setScale(float s) {
    if (!isfinite(s)) return;
    scale_ = std::max(0.6f, std::min(1.4f, s));
  }
  void setBreathMul(float m) {
    if (!isfinite(m)) return;
    breathMul_ = std::max(0.0f, std::min(2.5f, m));
  }
  /* Speaking state: a gentle procedural nod so the face looks alive while the
     subtitle pages advance (there is no speaker on this board). */
  void setSpeaking(bool on) { if (on && !speaking_) talkPhase_ = 0.0f; speaking_ = on; }
  void setTalkLevel(float l) {
    if (isfinite(l)) talkLevel_ = ease::clampf(l, 0.0f, 1.0f);
  }
  void setBlinkMul(float m) {
    if (!isfinite(m)) return;
    blinkMul_ = std::max(0.3f, std::min(2.5f, m));
  }
  void setBaseGaze(float x, float y) {
    if (!isfinite(x) || !isfinite(y)) return;
    baseGX_ = std::max(-1.0f, std::min(1.0f, x));
    baseGY_ = std::max(-1.0f, std::min(1.0f, y));
  }

  void confused() { confusedUntil_ = lastNow_ + 900u; }

  void lookAt(float x, float y) {
    if (!isfinite(x) || !isfinite(y)) return;
    gazeReqX_ = std::max(-1.0f, std::min(1.0f, x));
    gazeReqY_ = std::max(-1.0f, std::min(1.0f, y));
    gazeReqUntil_ = lastNow_ + 4000u;
  }

  void tick(uint32_t nowMs) {
    if (lastNow_ == 0u) {
      lastNow_ = nowMs;
      nextBlink_ = nowMs + 2600u;
      nextSaccade_ = nowMs + 1800u;
    }
    uint32_t dtMs = nowMs - lastNow_;
    if (dtMs > 120u) dtMs = 120u;
    lastNow_ = nowMs;
    float dt = (float)dtMs / 1000.0f;
    /* exponential smoothing: the same motion at 15 fps and at 60 fps */
    float k = ease::smooth(dt, 11.0f);

    bool comp = compact_ || userCompact_;
    applyTarget(expr_, tgt_);
    if (comp) {
      for (int i = 0; i < 2; i++) {
        tgt_.eye[i].w *= 0.80f;
        tgt_.eye[i].h *= 0.70f;
        tgt_.eye[i].yoff -= 8.0f;
      }
      tgt_.mouthW = 0.0f;
    }
    for (int i = 0; i < 2; i++) {
      tgt_.eye[i].w *= scale_;
      tgt_.eye[i].h *= scale_;
    }

    // Smooth pose interpolation (1:1 with Studio tickEyes)
    for (int i = 0; i < 2; i++) {
      EyeP &c = cur_.eye[i];
      const EyeP &t = tgt_.eye[i];
      c.w     += (t.w     - c.w)     * k;
      c.h     += (t.h     - c.h)     * k;
      c.r     += (t.r     - c.r)     * k;
      c.lid   += (t.lid   - c.lid)   * k;
      c.slope += (t.slope - c.slope) * k;
      c.cheek += (t.cheek - c.cheek) * k;
      c.yoff  += (t.yoff  - c.yoff)  * k;
      c.heart += (t.heart - c.heart) * k;
    }
    cur_.mouthW += (tgt_.mouthW - cur_.mouthW) * k;
    cur_.mouthC += (tgt_.mouthC - cur_.mouthC) * k;
    cur_.mouthO += (tgt_.mouthO - cur_.mouthO) * k;

    // Gaze target (Studio-compatible poses, delta-time smoothing)
    float tx = 0.0f, ty = 0.0f;
    /* Deadline comparisons use (int32_t)(a - b) so they stay correct across the
       49.7-day millis() rollover (a plain uint32_t `<` does not). */
    if ((int32_t)(nowMs - gazeReqUntil_) < 0) {
      tx = gazeReqX_;
      ty = gazeReqY_;
    } else if (expr_ == Expr::THINK) {
      tx = 0.75f;
      ty = -0.65f;
    } else if (expr_ == Expr::DIZZY) {
      tx = cosf((float)nowMs * 0.009f) * 0.85f;
      ty = sinf((float)nowMs * 0.009f) * 0.75f;
    } else if (expr_ == Expr::SHY) {
      tx = -0.55f + sinf((float)nowMs * 0.003f) * 0.15f;
      ty = 0.55f;
    } else if (expr_ == Expr::PARTY) {
      tx = sinf((float)nowMs * 0.007f) * 0.65f;
      ty = sinf((float)nowMs * 0.014f) * 0.35f;
    } else if (expr_ == Expr::CYBER) {
      tx = sinf((float)nowMs * 0.0055f) * 0.90f;
      ty = 0.0f;
    } else if (fabsf(baseGX_) > 0.02f || fabsf(baseGY_) > 0.02f) {
      tx = baseGX_;
      ty = baseGY_;
    } else {
      if ((int32_t)(nowMs - nextSaccade_) >= 0) {
        uint32_t span = 1400u + (rng() % 2800u);
        nextSaccade_ = nowMs + (uint32_t)((float)span / blinkMul_);
        if ((rng() % 10u) < 3u) {
          idleGX_ = 0.0f;
          idleGY_ = 0.0f;
        } else {
          idleGX_ = ((float)(rng() % 200u) / 100.0f - 1.0f) * 0.75f;
          idleGY_ = ((float)(rng() % 200u) / 100.0f - 1.0f) * 0.35f;
        }
      }
      tx = idleGX_;
      ty = idleGY_;
    }
    /* Velocity-limited chase: saccades read as eye movements instead of
       instantaneous jumps, and stay frame-rate independent. */
    float vmax = ((int32_t)(nowMs - gazeReqUntil_) < 0) ? 7.5f : 4.2f;
    gazeX_ = ease::chase(gazeX_, tx, vmax, dt);
    gazeY_ = ease::chase(gazeY_, ty, vmax * 0.7f, dt);

    /* Natural blinking: asymmetric envelope (fast close, short hold, slower
       open), occasional long "sigh" blink, double and triple chains. */
    if (!blinking_ && (int32_t)(nowMs - nextBlink_) >= 0) {
      blinking_  = true;
      blinkStart_ = nowMs;
      bool sleepy = (expr_ == Expr::SLEEPY);
      blinkClose_ = sleepy ? 200u : 90u;
      blinkHold_  = sleepy ? 120u : 40u;
      blinkOpen_  = sleepy ? 320u : 150u;
      uint32_t r = rng() % 100u;
      if (r < 5u)                        blinkHold_ += 120u;   /* long blink    */
      else if (r >= 18u && r < 30u)      chain_ = 2u;          /* double blink  */
      else if (r >= 30u && r < 34u)      chain_ = 3u;          /* triple blink  */
      else                               chain_ = 0u;
    }
    if (blinking_) {
      blink_ = ease::blink_envelope(nowMs - blinkStart_, blinkClose_, blinkHold_, blinkOpen_);
      if (nowMs - blinkStart_ >= blinkClose_ + blinkHold_ + blinkOpen_) {
        blinking_ = false;
        blink_    = 0.0f;
        if (chain_ > 1u) { chain_--; nextBlink_ = nowMs + 130u; }
        else {
          chain_ = 0u;
          uint32_t span = 2200u + (rng() % 3800u);
          nextBlink_ = nowMs + (uint32_t)((float)span / blinkMul_);
        }
      }
    }

    /* Spring-driven expression bounce (subtle overshoot instead of a decay). */
    bounceSpring_.step(bounce_, dt, 120.0f, 13.0f);
    bounce_ = std::max(0.0f, bounce_ - dt * 2.2f);
    if (speaking_) talkPhase_ += dt;
  }

  void render() {
    g_.clear();
    bool comp = compact_ || userCompact_;
    float tSec = (float)lastNow_ * 0.001f;
    float breath = sinf(tSec * 2.1f) * (expr_ == Expr::SLEEPY ? 1.8f : 0.8f) * breathMul_;
    float ex = gazeX_ * 9.0f;
    float ey = gazeY_ * 4.5f;
    float shakeX = 0.0f;
    if ((int32_t)(lastNow_ - confusedUntil_) < 0) {
      shakeX = sinf(tSec * 36.0f) * 5.0f;
    } else if (expr_ == Expr::ANGRY) {
      shakeX = ((int)(rng() % 3u) - 1) * 0.7f;
    }
    float bounceY = bounceSpring_.x * -2.5f;
    if (speaking_) {
      float amp = (talkLevel_ > 0.02f) ? talkLevel_ : 0.55f;
      bounceY += -fabsf(sinf(talkPhase_ * 9.0f)) * amp * 1.6f;   /* talking nod */
    }
    if (expr_ == Expr::PARTY) {
      bounceY += -fabsf(sinf(tSec * 14.0f)) * 4.2f;
    } else if (expr_ == Expr::EXCITED) {
      bounceY += sinf(tSec * 22.0f) * 2.0f;
    }

    for (int i = 0; i < 2; i++) {
      const EyeP &p = cur_.eye[i];
      int cx = (int)lroundf((i == 0 ? 38.0f : 90.0f) + ex + shakeX);
      int cy = (int)lroundf(29.0f + p.yoff + ey * 0.8f + bounceY);

      if (p.heart > 0.45f) {
        drawHeart(cx, cy, (int)lroundf(8.0f + 1.2f * sinf(tSec * 10.0f)));
        continue;
      }

      float fullH = p.h + breath;
      if (expr_ == Expr::PARTY) {
        fullH *= (0.80f + 0.24f * sinf(tSec * 14.0f + (float)i * 1.4f));
      }
      fullH *= (1.0f + 0.12f * gazeX_ * (i == 1 ? 1.0f : -1.0f));
      int w = std::max(6, (int)lroundf(p.w));
      int h = std::max(2, (int)lroundf(fullH * (1.0f - 0.90f * blink_)));
      int r = (int)lroundf(p.r * (h < (int)fullH && fullH > 1.0f ? (float)h / fullH : 1.0f));
      r = std::max(0, std::min(r, std::min(w / 2, h / 2)));

      int x = cx - w / 2;
      int y = cy - h / 2;
      if (expr_ == Expr::PARTY) {
        y += (int)lroundf(sinf(tSec * 14.0f + (float)i * 2.0f) * 2.0f);
      }
      g_.color(1);
      g_.rbox(x, y, w, h, r);

      // Slanted top eyelids (sad / angry / sleepy / think / cool / shy)
      g_.color(0);
      float lid = p.lid * fullH;
      if (lid > 0.8f && h > 6) {
        float slope = p.slope * 0.24f * (float)w * 0.5f;
        int inn = (i == 0) ? 1 : -1;
        int aL = std::max(0, (int)lroundf(lid + (inn == -1 ? slope : -slope)));
        int aR = std::max(0, (int)lroundf(lid + (inn == 1 ? slope : -slope)));
        g_.tri(x - 1, y - 1, x + w + 1, y - 1, x + w + 1, y + aR);
        g_.tri(x - 1, y - 1, x + w + 1, y + aR, x - 1, y + aL);
      }

      // Happy / shy / excited / party cheek cutout
      if (p.cheek > 0.08f && h > 6) {
        int rad = (int)lroundf((float)w * 0.82f);
        int cutY = y + h + rad - (int)lroundf(p.cheek * (float)h * 0.92f);
        g_.disc(cx, cutY, rad);
      }

      // Special expression details (1:1 with Studio renderEyes)
      if (expr_ == Expr::COOL && h > 6) {
        int sw = (((int)floorf(tSec * 30.0f) + i * 16) % (w + 14)) - 7;
        g_.color(0);
        g_.line(x + sw - 4, y + h, x + sw + 5, y);
        g_.line(x + sw - 3, y + h, x + sw + 6, y);
      } else if (expr_ == Expr::DIZZY && h > 10) {
        float a = tSec * 11.0f + (float)i * 3.14159265f;
        g_.color(0);
        g_.disc(cx + (int)lroundf(cosf(a) * (float)w * 0.22f),
                cy + (int)lroundf(sinf(a) * (float)h * 0.22f), 3);
      } else if (expr_ == Expr::CYBER && h > 4) {
        int sc = (int)lroundf((sinf(tSec * 7.0f) * 0.5f + 0.5f) * (float)(w - 8)) + 4;
        g_.color(0);
        g_.box(x, y + h / 2 - 1, w, 3);
        g_.color(1);
        g_.disc(x + sc, y + h / 2, 3);
      } else if (h > 18 && p.lid < 0.20f && p.cheek < 0.10f && blink_ < 0.20f && expr_ != Expr::SLEEPY) {
        int sx = x + w / 4 - (int)lroundf(gazeX_ * 2.0f);
        int sy = y + h / 4 - (int)lroundf(gazeY_ * 1.5f);
        g_.color(0);
        g_.rbox(sx, sy, 5, 5, 2);          /* rounder, slightly larger pupil (matches Studio) */
        g_.color(1);
        g_.rbox(sx + 1, sy + 1, 2, 2, 1);  /* catchlight: the face reads as alive */
      }

      if (expr_ == Expr::SHY) {
        g_.color(1);
        for (int b = -1; b <= 1; b++) {
          g_.line(cx + b * 4 - 1, y + h + 5, cx + b * 4 + 1, y + h + 3);
        }
      }
    }

    // Animated sparkles for excited / party / dizzy
    if (spark_ && !comp && (expr_ == Expr::EXCITED || expr_ == Expr::PARTY || expr_ == Expr::DIZZY)) {
      g_.color(1);
      for (uint32_t s = 0; s < 3u; s++) {
        uint32_t ph = (lastNow_ / 180u) + s * 37u;
        int sx = 12 + (int)((ph * 53u) % 104u);
        int sy = 8 + (int)((ph * 29u) % 42u);
        g_.line(sx - 2, sy, sx + 2, sy);
        g_.line(sx, sy - 2, sx, sy + 2);
      }
    }

    // Subtle mouth when not showing subtitles / compact mode
    if (!comp && cur_.mouthW > 3.0f) {
      int mx = (int)lroundf(64.0f + ex * 0.45f + shakeX * 0.5f);
      int my = (int)lroundf(54.0f + breath * 0.5f + ey * 0.25f);
      g_.color(1);
      if (cur_.mouthO > 0.25f) {
        int mr = (int)lroundf(2.0f + cur_.mouthO * 2.5f);
        g_.disc(mx, my, mr);
        g_.color(0);
        g_.disc(mx, my, std::max(1, mr - 1));
      } else {
        int hw = (int)lroundf(cur_.mouthW * 0.5f);
        int drop = (int)lroundf(cur_.mouthC * 4.0f);
        g_.line(mx - hw, my - drop / 2, mx, my + drop);
        g_.line(mx, my + drop, mx + hw, my - drop / 2);
      }
    }

    // Listening indicator just BELOW the 0..9 px HUD band (the HUD mic icon
    // owns that corner and is drawn after the face, so a dot at y=6 was hidden).
    if (listening_) {
      int pr = (sinf(tSec * 12.0f) > 0.0f) ? 3 : 2;
      g_.color(1);
      g_.disc(6, 13, pr);
    }
  }

private:
  struct EyeP {
    float w, h, r, lid, slope, cheek, yoff, heart;
  };
  struct Pose {
    EyeP eye[2];
    float mouthW, mouthC, mouthO;
  };

  uint32_t rng() {
    seed_ = seed_ * 1664525u + 1013904223u;
    return seed_;
  }

  void drawHeart(int cx, int cy, int r) {
    g_.color(1);
    int hr = std::max(3, r / 2 + 1);
    g_.disc(cx - hr + 1, cy - hr / 2, hr);
    g_.disc(cx + hr - 1, cy - hr / 2, hr);
    g_.tri(cx - hr * 2 + 1, cy - 1, cx + hr * 2 - 1, cy - 1, cx, cy + r + 2);
  }

  void applyTarget(Expr e, Pose &p) const {
    float dr = (float)defaultR_;
    EyeP base = {26.0f, 34.0f, std::max(dr, 10.0f), 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
    p.eye[0] = base;
    p.eye[1] = base;
    p.mouthW = 10.0f;
    p.mouthC = 0.25f;
    p.mouthO = 0.0f;

    switch (e) {
      case Expr::HAPPY:
        p.eye[0] = p.eye[1] = {28.0f, 30.0f, 12.0f, 0.0f, 0.0f, 0.62f, -2.0f, 0.0f};
        p.mouthW = 20.0f; p.mouthC = 1.0f;
        break;
      case Expr::SAD:
        p.eye[0] = p.eye[1] = {24.0f, 32.0f, 10.0f, 0.30f, -0.90f, 0.0f, 3.0f, 0.0f};
        p.mouthW = 14.0f; p.mouthC = -0.85f;
        break;
      case Expr::ANGRY:
        p.eye[0] = p.eye[1] = {30.0f, 28.0f, 5.0f, 0.34f, 1.0f, 0.0f, 1.0f, 0.0f};
        p.mouthW = 18.0f; p.mouthC = -0.45f;
        break;
      case Expr::SLEEPY:
        p.eye[0] = p.eye[1] = {28.0f, 15.0f, 7.0f, 0.28f, -0.20f, 0.0f, 4.0f, 0.0f};
        p.mouthW = 8.0f; p.mouthC = 0.0f; p.mouthO = 0.55f;
        break;
      case Expr::LOVE:
        p.eye[0] = p.eye[1] = {26.0f, 26.0f, 10.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f};
        p.mouthW = 18.0f; p.mouthC = 0.90f;
        break;
      case Expr::SURPRISED:
        p.eye[0] = p.eye[1] = {30.0f, 42.0f, 14.0f, 0.0f, 0.0f, 0.0f, -2.0f, 0.0f};
        p.mouthW = 10.0f; p.mouthO = 1.0f;
        break;
      case Expr::WINK:
        p.eye[0] = {28.0f, 32.0f, 11.0f, 0.0f, 0.0f, 0.50f, -1.0f, 0.0f};
        p.eye[1] = {28.0f, 4.0f,  2.0f,  0.0f, 0.0f, 0.0f,  0.0f, 0.0f};
        p.mouthW = 18.0f; p.mouthC = 0.90f;
        break;
      case Expr::THINK:
        p.eye[0] = {21.0f, 26.0f, 8.0f,  0.18f, 0.50f, 0.0f, 1.0f,  0.0f};
        p.eye[1] = {27.0f, 36.0f, 10.0f, 0.0f,  0.0f,  0.0f, -2.0f, 0.0f};
        p.mouthW = 9.0f; p.mouthC = -0.10f;
        break;
      case Expr::COOL:
        p.eye[0] = p.eye[1] = {34.0f, 14.0f, 4.0f, 0.14f, 0.35f, 0.0f, 1.0f, 0.0f};
        p.mouthW = 16.0f; p.mouthC = 0.65f;
        break;
      case Expr::DIZZY:
        p.eye[0] = {28.0f, 28.0f, 14.0f, 0.0f, 0.0f, 0.0f, -1.0f, 0.0f};
        p.eye[1] = {22.0f, 22.0f, 11.0f, 0.0f, 0.0f, 0.0f,  2.0f, 0.0f};
        p.mouthW = 10.0f; p.mouthC = 0.0f; p.mouthO = 0.75f;
        break;
      case Expr::SHY:
        p.eye[0] = p.eye[1] = {23.0f, 28.0f, 10.0f, 0.08f, -0.25f, 0.38f, 3.0f, 0.0f};
        p.mouthW = 8.0f; p.mouthC = 0.35f;
        break;
      case Expr::EXCITED:
        p.eye[0] = p.eye[1] = {30.0f, 38.0f, 14.0f, 0.0f, 0.0f, 0.48f, -2.0f, 0.0f};
        p.mouthW = 24.0f; p.mouthC = 1.10f;
        break;
      case Expr::PARTY:
        p.eye[0] = p.eye[1] = {28.0f, 32.0f, 12.0f, 0.0f, 0.0f, 0.42f, -1.0f, 0.0f};
        p.mouthW = 22.0f; p.mouthC = 1.0f;
        break;
      case Expr::CYBER:
        p.eye[0] = p.eye[1] = {34.0f, 11.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
        p.mouthW = 14.0f; p.mouthC = 0.0f;
        break;
      case Expr::NEUTRAL:
      default:
        break;
    }
  }

  G &g_;
  int defaultR_;
  Expr expr_ = Expr::NEUTRAL;
  bool compact_ = false;
  bool userCompact_ = false;
  bool listening_ = false;
  bool spark_ = true;
  float scale_ = 1.0f;
  float breathMul_ = 1.0f;
  float blinkMul_ = 1.0f;
  float baseGX_ = 0.0f, baseGY_ = 0.0f;
  Pose cur_{};
  Pose tgt_{};

  float gazeX_ = 0.0f, gazeY_ = 0.0f;
  float gazeReqX_ = 0.0f, gazeReqY_ = 0.0f;
  float idleGX_ = 0.0f, idleGY_ = 0.0f;
  float blink_ = 0.0f;
  float bounce_ = 0.0f;
  bool  blinking_ = false;
  uint8_t chain_ = 0u;
  uint32_t blinkClose_ = 90u, blinkHold_ = 40u, blinkOpen_ = 150u;
  bool  speaking_ = false;
  float talkLevel_ = 0.0f;
  float talkPhase_ = 0.0f;
  ease::Spring bounceSpring_;

  uint32_t lastNow_ = 0u;
  uint32_t blinkStart_ = 0u;
  uint32_t nextBlink_ = 2600u;
  uint32_t nextSaccade_ = 1800u;
  uint32_t gazeReqUntil_ = 0u;
  uint32_t confusedUntil_ = 0u;
  uint32_t seed_ = 0x5A3C9E17u;
};
