// anim_pack.h - 22 full-screen animations for the Deskbot OLED (128x64, 1 bit), each with the EVENT that should start it.
//
// Independent of eyes.h: it only needs a graphics class G with  clear() color(int) px(x,y) line(x0,y0,x1,y1)
// box(x,y,w,h) disc(cx,cy,r) tri(x0,y0,x1,y1,x2,y2)  - the same Gfx you already pass to Eyes<G>. C++11, no Arduino/IDF calls,
// no heap, no <string>. Every animation starts from and returns to the normal neutral eyes (26x34 at x=38/90, y=29), so the
// cut to your own Eyes engine is invisible.
//
//   Anim<Gfx> anim(gfx);
//   // every UI frame (e.g. every 25 ms):
//   anim.tick(millis_now);
//   if (anim.active()) anim.render(); else eyes.render();      // keep calling eyes.tick() as usual
//   // when something happens:
//   anim.trigger(EV_THINKING);  ...  anim.stop();               // loops end with stop()
//
#pragma once
#include <stdint.h>
#include <math.h>
#include <string.h>

enum AnimId { AN_NONE = -1, AN_SCAN = 0, AN_LOADING, AN_WIFI, AN_HEARTBEAT, AN_DIZZY, AN_GLITCH, AN_SLEEP, AN_STARS, AN_PEEK, AN_CLOCK, AN_ALARM,
               AN_MIC, AN_PING, AN_IDEA, AN_MUSIC, AN_CONFETTI, AN_HOURGLASS, AN_GEARS, AN_BORED,
               AN_RAIN, AN_WAVE, AN_COUNTDOWN, AN_COUNT };

// What happens in the robot -> which animation. (EV_* are the "causes".)
enum AnimEvent {
  EV_NONE = 0,
  EV_VISION,           // camera photo is taken for "ce vezi?" / "citeste"            -> SCAN   (loop, until the answer comes: stop())
  EV_THINKING,         // waiting for STT / chat answer longer than ~0.8 s            -> LOADING (loop, until stop())
  EV_WIFI_CONNECTING,  // boot / reconnect                                            -> WIFI    (loop, until EV_WIFI_OK or stop())
  EV_WIFI_OK,          // got an IP address                                           -> WIFI connected (1.6 s)
  EV_PRAISE,           // "te iubesc", "bravo", "esti super", "multumesc"             -> HEARTBEAT (3.4 s)
  EV_ERROR_REPEAT,     // 3 API errors in a row or HTTP 429 (daily limit)             -> DIZZY (2.8 s)
  EV_NET_LOST,         // WiFi dropped / key rejected                                  -> GLITCH (2 s; loop with a=1)
  EV_SLEEP,            // 10 min without anyone, night hours, "noapte buna"            -> SLEEP (screen goes off like a CRT, holds black)
  EV_WAKE,             // wake word / BOOT button / motion while asleep               -> SLEEP reverse (screen turns on)
  EV_SUCCESS,          // setup saved, task done, "gata", "genial", "felicitari"       -> STARS (2.6 s)
  EV_PERSON_ARRIVED,   // camera: somebody came back after being away                 -> PEEK (3 s)  (also wakes a sleeping robot)
  EV_TIME,             // "cat e ceasul" - pass hour and minute: trigger(EV_TIME,h,m) -> CLOCK (4.2 s)
  EV_TIMER,            // alarm / timer / reminder is due (a=1: ring until stop())    -> ALARM (3.4 s)
  EV_LISTEN,           // microphone is recording (after the wake word)               -> MIC equalizer (loop, until stop(); feed anim.setLevel(0..1))
  EV_WAKEWORD,         // "Hi ESP" was just detected                                  -> PING (ripples, 1 s)
  EV_IDEA,             // "am o idee" / when the answer is a good idea                  -> IDEA (light bulb, 2.6 s)
  EV_MUSIC,            // "canta", "muzica", "danseaza"                                 -> MUSIC (dancing eyes + notes, 4.2 s; a=1 loop)
  EV_CONFETTI,         // "la multi ani", "petrecere", big success                      -> CONFETTI (3.6 s)
  EV_TIMER_SET,        // a timer was started                                           -> HOURGLASS (2.6 s)
  EV_SETUP,            // setup portal (BOOT held 3 s / no WiFi saved)                  -> GEARS (loop)
  EV_BORED,            // 4 min without anyone, before it falls asleep                  -> BORED (3.8 s)
  EV_RAIN,             // "ploua afara" / weather talk                           -> RAIN (3.6 s)
  EV_WAVE,             // "salut", "buna" - greeting                             -> WAVE (1.8 s)
  EV_COUNTDOWN,        // last 3 s of a timer, a = seconds left                  -> COUNTDOWN (1.1 s)
  EV_STOP              // end any looping animation
};

struct AnimInfo { const char *name; int durMs; const char *eventRo; };   // durMs 0 = loops until stop()
static const AnimInfo ANIM_INFO[AN_COUNT] = {
  {"scan",      0,    "Cand face poza pentru \"ce vezi?\" (EV_VISION) - pana vine raspunsul"},
  {"loading",   0,    "Cand asteapta raspunsul de la AI mai mult de 0,8 s (EV_THINKING)"},
  {"wifi",      0,    "La pornire / reconectare WiFi (EV_WIFI_CONNECTING), apoi EV_WIFI_OK"},
  {"heartbeat", 3400, "Cand ii spui \"te iubesc\", \"bravo\", \"multumesc\" (EV_PRAISE)"},
  {"dizzy",     2800, "Dupa 3 erori API la rand sau limita zilnica atinsa (EV_ERROR_REPEAT)"},
  {"glitch",    2000, "Cand pica WiFi-ul sau cheia e respinsa (EV_NET_LOST)"},
  {"sleep",     0,    "Dupa 10 min fara nimeni / noaptea / \"noapte buna\" (EV_SLEEP); se trezeste cu EV_WAKE"},
  {"stars",     2600, "Cand se salveaza setarile sau ii spui \"felicitari\", \"genial\" (EV_SUCCESS)"},
  {"peek",      3000, "Cand camera vede ca s-a intors cineva dupa o pauza (EV_PERSON_ARRIVED)"},
  {"clock",     4200, "Cand intrebi \"cat e ceasul\" (EV_TIME cu ora si minutul)"},
  {"alarm",     3400, "Cand expira un timer / alarma / reminder (EV_TIMER)"},
  {"mic",       0,    "Cat timp te asculta, dupa wake word (EV_LISTEN) - bare care reactioneaza la voce"},
  {"ping",      1000, "Imediat dupa ce aude \"Hi ESP\" (EV_WAKEWORD)"},
  {"idea",      2600, "Cand zici \"am o idee\" (EV_IDEA)"},
  {"music",     4200, "Cand zici \"canta\", \"muzica\", \"danseaza\" (EV_MUSIC)"},
  {"confetti",  3600, "Cand zici \"la multi ani\", \"petrecere\" (EV_CONFETTI)"},
  {"hourglass", 2600, "Cand pornesti un timer (EV_TIMER_SET)"},
  {"gears",     0,    "Cat timp e in modul de setup (EV_SETUP)"},
  {"bored",     3800, "Dupa 4 min fara nimeni, inainte sa adoarma (EV_BORED)"},
  {"rain",      3600, "Cand zici ca ploua / intrebi de vreme rea (EV_RAIN)"},
  {"wave",      1800, "Cand te saluta: \"salut\", \"buna\" (EV_WAVE)"},
  {"countdown", 1100, "Ultimele 3 secunde din timer, cifra mare (EV_COUNTDOWN, a = secunde)"},
};

static inline bool animIsAlnum(char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
}

// Whole-word occurrence of `p` in `s`: the neighbours of the match must not be
// letters/digits, so "mersi" no longer matches "imersiune" and "canta" no
// longer matches "incantat".
static inline bool animPhraseAt(const char *s, const char *p) {
  size_t pl = strlen(p);
  if (!pl) return false;
  for (const char *q = s; (q = strstr(q, p)) != nullptr; q++) {
    if ((q == s || !animIsAlnum(q[-1])) && !animIsAlnum(q[pl])) return true;
  }
  return false;
}

// Spoken phrase -> event. Pass text that is already lower case without diacritics.
// norm_text() turns '-' into a space, so only space-separated phrases are listed.
inline AnimEvent animEventFromText(const char *s) {
  if (!s) return EV_NONE;
  static const struct { const char *p; AnimEvent e; } T[] = {
    {"te iubesc", EV_PRAISE}, {"bravo", EV_PRAISE}, {"esti super", EV_PRAISE}, {"esti cel mai bun", EV_PRAISE}, {"multumesc", EV_PRAISE}, {"mersi", EV_PRAISE},
    {"felicitari", EV_SUCCESS}, {"genial", EV_SUCCESS}, {"perfect", EV_SUCCESS},
    {"noapte buna", EV_SLEEP}, {"somn usor", EV_SLEEP}, {"adormi", EV_SLEEP},
    {"trezeste te", EV_WAKE}, {"culca te", EV_SLEEP}, {"buna dimineata", EV_WAKE},
    {"cat e ceasul", EV_TIME}, {"ce ora e", EV_TIME}, {"cat e ora", EV_TIME},
    {"am o idee", EV_IDEA}, {"ideea", EV_IDEA},
    {"canta", EV_MUSIC}, {"muzica", EV_MUSIC}, {"danseaza", EV_MUSIC}, {"cantec", EV_MUSIC},
    {"la multi ani", EV_CONFETTI}, {"petrecere", EV_CONFETTI}, {"sarbatoare", EV_CONFETTI},
    {"ploua", EV_RAIN}, {"ploaie", EV_RAIN}, {"burnita", EV_RAIN}, {"ninsoare", EV_RAIN},
    {"salut", EV_WAVE}, {"buna seara", EV_WAVE}, {"hello", EV_WAVE},
  };
  for (unsigned i = 0; i < sizeof T / sizeof T[0]; i++) if (animPhraseAt(s, T[i].p)) return T[i].e;
  return EV_NONE;
}
inline AnimId animIdFromName(const char *n) {
  if (!n) return AN_NONE;
  for (int i = 0; i < AN_COUNT; i++) if (strcmp(n, ANIM_INFO[i].name) == 0) return (AnimId)i;
  return AN_NONE;
}

#define ANIM_OFF_T 1200.0f
#define ANIM_ON_T 900.0f
template <class G>
class Anim {
 public:
  explicit Anim(G &g) : g_(g) {}

  bool active() const { return id_ != AN_NONE; }
  AnimId id() const { return id_; }
  bool sleeping() const { return id_ == AN_SLEEP; }
  // Voice level 0..1 for the MIC animation (call it from the UI loop with the mic's loudness; without it the bars move on their own).
  void setLevel(float v) {
    if (!isfinite(v)) return;
    lvlT_ = v < 0 ? 0 : (v > 1 ? 1 : v);
    lvlStamp_ = last_;
  }

  // Start by cause. Returns false if it was ignored (e.g. something other than a wake-up while the robot sleeps).
  bool trigger(AnimEvent e, int a = 0, int b = 0) {
    if (e == EV_STOP) { stop(); return true; }
    if (id_ == AN_SLEEP) { if (e == EV_WAKE || e == EV_PERSON_ARRIVED) { wake(); return true; } if (e == EV_TIMER) return start(AN_ALARM, a); if (e == EV_SETUP) return start(AN_GEARS); return false; }
    switch (e) {
      case EV_VISION:          return start(AN_SCAN);
      case EV_THINKING:        if (id_ == AN_LOADING) return true; return start(AN_LOADING);
      case EV_WIFI_CONNECTING: if (id_ == AN_WIFI) return true; return start(AN_WIFI, 0);
      case EV_WIFI_OK:         return start(AN_WIFI, 1);
      case EV_PRAISE:          return start(AN_HEARTBEAT);
      case EV_ERROR_REPEAT:    return start(AN_DIZZY);
      case EV_NET_LOST:        return start(AN_GLITCH, a);
      case EV_SLEEP:           return start(AN_SLEEP);
      case EV_SUCCESS:         return start(AN_STARS);
      case EV_PERSON_ARRIVED:  return start(AN_PEEK);
      case EV_TIME:            return start(AN_CLOCK, a, b);
      case EV_TIMER:           return start(AN_ALARM, a);
      case EV_LISTEN:          if (id_ == AN_MIC) return true; return start(AN_MIC);
      case EV_WAKEWORD:        return start(AN_PING);
      case EV_IDEA:            return start(AN_IDEA);
      case EV_MUSIC:           return start(AN_MUSIC, a);
      case EV_CONFETTI:        return start(AN_CONFETTI);
      case EV_TIMER_SET:       return start(AN_HOURGLASS);
      case EV_SETUP:           if (id_ == AN_GEARS) return true; return start(AN_GEARS);
      case EV_BORED:           return start(AN_BORED);
      case EV_RAIN:            return start(AN_RAIN);
      case EV_WAVE:            return start(AN_WAVE);
      case EV_COUNTDOWN:       return start(AN_COUNTDOWN, a);
      case EV_WAKE: case EV_NONE: default: return false;
    }
  }
  // Start directly (a, b = parameters: CLOCK hour/minute, WIFI 1 = connected, GLITCH/ALARM 1 = loop).
  bool start(AnimId id, int a = 0, int b = 0) {
    if (id <= AN_NONE || id >= AN_COUNT) return false;
    /* Re-triggering the loop that is already playing (LISTEN, THINKING, SETUP...)
       must not restart its clock: the picture would jump back to frame 0. */
    if (id_ == id && dur_ == 0 && outro_ < 0 && a == a_ && b == b_) return true;
    id_ = id; a_ = a; b_ = b; t_ = 0; outro_ = -1; sp_ = 0; ps_ = 0;
    dur_ = ANIM_INFO[id].durMs;
    if (id == AN_WIFI && a == 1) dur_ = 1600;
    if ((id == AN_GLITCH || id == AN_ALARM || id == AN_MUSIC) && a == 1) dur_ = 0;
    if (id == AN_ALARM && a == 0) dur_ = 3400;
    if (id == AN_GLITCH && a == 0) dur_ = 2000;
    return true;
  }
  // Ends a looping animation with a quick blink (a fixed-length one is simply cut).
  void stop() {
    if (id_ == AN_NONE) return;
    if (id_ == AN_SLEEP) { wake(); return; }
    if (outro_ < 0) outro_ = 0;
  }
  void wake() {
    if (id_ != AN_SLEEP) return;
    if (sp_ == 1) { sp_ = 2; ps_ = 0; }
    else if (sp_ == 0) { sp_ = 2; ps_ = (ANIM_OFF_T - ps_) * ANIM_ON_T / ANIM_OFF_T; }
  }

  void tick(uint32_t ms) {
    if (!started_) { last_ = ms; started_ = true; }
    uint32_t dt = ms - last_; last_ = ms; if (dt > 100) dt = 100;
    if (id_ == AN_NONE) return;
    float d = (float)dt;
    { bool live = (uint32_t)(last_ - lvlStamp_) < 400 && lvlStamp_ != 0; float tgt = live ? lvlT_ : 0.38f + 0.22f * sinf(last_ * 0.006f); lvl_ += (tgt - lvl_) * (live ? 0.45f : 0.2f); }
    if (outro_ >= 0) { outro_ += d; if (outro_ >= 130) { id_ = AN_NONE; return; } }
    if (id_ == AN_SLEEP) {
      ps_ += d;
      if (sp_ == 0 && ps_ >= ANIM_OFF_T) { sp_ = 1; ps_ = 0; }
      else if (sp_ == 2 && ps_ >= ANIM_ON_T) { id_ = AN_NONE; }
      return;
    }
    t_ += d;
    /* A fixed-length animation fades into the normal eyes instead of being cut:
       the 130 ms outro is the same blink that stop() uses, so the pack never
       ends on a hard frame (that looked like a dropped frame on the OLED). */
    if (dur_ > 0 && t_ >= dur_) { dur_ = -1; if (outro_ < 0) outro_ = 0; }
  }

  void render() {
    if (id_ == AN_NONE) return;
    g_.clear(); g_.color(1);
    if (outro_ >= 0 && id_ != AN_SLEEP) { float k = 1.0f - sm(outro_ / 120.0f); eyeBase(1, 1, 0, 0, k < 0.06f ? 0.06f : k); g_.color(1); return; }
    switch (id_) {
      case AN_SCAN: rScan(); break;
      case AN_LOADING: rLoading(); break;
      case AN_WIFI: rWifi(); break;
      case AN_HEARTBEAT: rHeart(); break;
      case AN_DIZZY: rDizzy(); break;
      case AN_GLITCH: rGlitch(); break;
      case AN_SLEEP: rSleep(); break;
      case AN_STARS: rStars(); break;
      case AN_PEEK: rPeek(); break;
      case AN_CLOCK: rClock(); break;
      case AN_ALARM: rAlarm(); break;
      case AN_MIC: rMic(); break;
      case AN_PING: rPing(); break;
      case AN_IDEA: rIdea(); break;
      case AN_MUSIC: rMusic(); break;
      case AN_CONFETTI: rConfetti(); break;
      case AN_HOURGLASS: rHourglass(); break;
      case AN_GEARS: rGears(); break;
      case AN_BORED: rBored(); break;
      case AN_RAIN: rRain(); break;
      case AN_WAVE: rWave(); break;
      case AN_COUNTDOWN: rCountdown(); break;
      default: break;
    }
    g_.color(1);
  }

 private:
  G &g_;
  AnimId id_ = AN_NONE; int a_ = 0, b_ = 0; float t_ = 0, dur_ = 0, outro_ = -1, ps_ = 0; int sp_ = 0;
  uint32_t last_ = 0; bool started_ = false; float lvl_ = 0, lvlT_ = 0; uint32_t lvlStamp_ = 0;

  // ---------- helpers ----------
  static float clamp01(float x) { return x < 0 ? 0 : (x > 1 ? 1 : x); }
  static float sm(float x) { x = clamp01(x); return x * x * (3 - 2 * x); }
  static float lerp(float a, float b, float t) { return a + (b - a) * t; }
  static float backOut(float x) { x = clamp01(x); const float c1 = 1.70158f, c3 = c1 + 1; float u = x - 1; return 1 + c3 * u * u * u + c1 * u * u; }
  static int ri(float v) { return (int)floorf(v + 0.5f); }
  static float hash(int n) { uint32_t x = (uint32_t)n * 2654435761u; x ^= x >> 15; x *= 2246822519u; x ^= x >> 13; return (x & 0xFFFF) / 65535.0f; }

  void fill(int x, int y, int w, int h) {                 // box with clipping, so it is safe for any G
    if (w <= 0 || h <= 0) return;
    int x1 = x + w, y1 = y + h; if (x < 0) x = 0; if (y < 0) y = 0; if (x1 > 128) x1 = 128; if (y1 > 64) y1 = 64;
    if (x1 > x && y1 > y) g_.box(x, y, x1 - x, y1 - y);
  }
  static int inset(int j, int H, int r) {                 // how far row j of a rounded box is cut in from the side
    float dy;
    if (j < r) dy = r - j - 0.5f; else if (j >= H - r) dy = j - (H - r) + 0.5f; else return 0;
    float v = (float)r * r - dy * dy; if (v < 0) v = 0;
    return ri(r - sqrtf(v));
  }
  void eye(float cx, float cy, float w, float h, float r, int xOff = 0) {   // rounded eye drawn row by row
    int W = ri(w), H = ri(h); if (W < 2) W = 2; if (H < 2) H = 2;
    int R = ri(r); if (R > W / 2) R = W / 2; if (R > H / 2) R = H / 2;
    int X = ri(cx - W / 2.0f) + xOff, Y = ri(cy - H / 2.0f);
    for (int j = 0; j < H; j++) { int in = inset(j, H, R); fill(X + in, Y + j, W - 2 * in, 1); }
  }
  // the normal neutral eyes, scaled: sx/sy size, dx/dy shift
  void eyeBase(float sx, float sy, float dx, float dy, float hk = 1) {
    for (int i = 0; i < 2; i++) eye((i ? 90 : 38) + dx, 29 + dy, 26 * sx, 34 * sy * hk, 13 * (sx < sy ? sx : sy));
  }
  void heart(int cx, int cy, int r) {
    if (r < 2) { fill(cx, cy, 1, 1); return; }
    g_.disc(cx - r / 2, cy - r / 4, r / 2 + 1); g_.disc(cx + r / 2, cy - r / 4, r / 2 + 1);
    g_.tri(cx - r - 1, cy - r / 4 + 2, cx + r + 1, cy - r / 4 + 2, cx, cy + r + 2);
  }
  void star4(float cx, float cy, float R, float rot) {      // 4-point sparkle: 8-point polygon filled as a fan
    if (R < 1.2f) { fill(ri(cx), ri(cy), 1, 1); return; }
    int px[8], py[8];
    for (int k = 0; k < 8; k++) { float a = rot + k * 0.785398f, rr = (k & 1) ? R * 0.30f : R; px[k] = ri(cx + cosf(a) * rr); py[k] = ri(cy + sinf(a) * rr); }
    for (int k = 0; k < 8; k++) g_.tri(ri(cx), ri(cy), px[k], py[k], px[(k + 1) & 7], py[(k + 1) & 7]);
  }
  void cross(int x, int y, int r) { g_.line(x - r, y, x + r, y); g_.line(x, y - r, x, y + r); }
  // Liang-Barsky: the ripple circles grow past the panel on purpose, so every
  // segment is clipped to 128x64 before it reaches the driver.
  void lineC(int x0, int y0, int x1, int y1) {
    const float xmin = -0.4f, ymin = -0.4f, xmax = 127.4f, ymax = 63.4f;
    float dx = (float)(x1 - x0), dy = (float)(y1 - y0), t0 = 0, t1 = 1;
    auto clip = [&](float p, float q) {
      if (p == 0) return q >= 0;
      float r = q / p;
      if (p < 0) { if (r > t1) return false; if (r > t0) t0 = r; }
      else       { if (r < t0) return false; if (r < t1) t1 = r; }
      return true;
    };
    if (!clip(-dx, (float)x0 - xmin) || !clip(dx, xmax - (float)x0) ||
        !clip(-dy, (float)y0 - ymin) || !clip(dy, ymax - (float)y0)) return;
    g_.line(ri(x0 + t0 * dx), ri(y0 + t0 * dy), ri(x0 + t1 * dx), ri(y0 + t1 * dy));
  }
  void thick(int x0, int y0, int x1, int y1) { lineC(x0, y0, x1, y1); lineC(x0, y0 + 1, x1, y1 + 1); lineC(x0 + 1, y0, x1 + 1, y1); }
  void arc(float cx, float cy, float r, float a0, float a1, int steps) {
    int px = 0, py = 0;
    for (int k = 0; k <= steps; k++) {
      float a = lerp(a0, a1, (float)k / steps);
      int x = ri(cx + cosf(a) * r), y = ri(cy + sinf(a) * r);
      if (k) thick(px, py, x, y);
      px = x; py = y;
    }
  }
  void smile(float cx, float cy, float hw, float depth) {
    int px = 0, py = 0, n = ri(hw);
    for (int dx = -n; dx <= n; dx++) { float u = (float)dx / (n ? n : 1); int x = ri(cx) + dx, y = ri(cy + depth * (1 - u * u)); if (dx > -n) { g_.line(px, py, x, y); g_.line(px, py + 1, x, y + 1); } px = x; py = y; }
  }

  // ---------- 1. SCAN: viewfinder + scanning beam, eyes follow it ----------
  void rScan() {
    float e = sm(t_ / 300.0f);
    eyeBase(1, lerp(1, 0.72f, e), 0, lerp(0, -1, e));
    float u = t_ / 1700.0f, pp = 0.5f - 0.5f * cosf(3.14159f * u), dir = sinf(3.14159f * u) >= 0 ? 1.0f : -1.0f;
    float bx = 10 + 108 * pp;
    g_.color(0);                                            // pupils look at the beam
    for (int i = 0; i < 2; i++) { int cx = (i ? 90 : 38) + ri((bx - 64) / 108.0f * 7), cy = 28; g_.disc(cx, cy, 5); }
    g_.color(1);
    for (int i = 0; i < 2; i++) { int cx = (i ? 90 : 38) + ri((bx - 64) / 108.0f * 7) - 2; fill(cx, 26, 2, 2); }   // tiny shine
    // beam: white edges with a black core -> readable over white eyes and over black background
    int x = ri(bx);
    fill(x - 1, 3, 3, 58); g_.color(0); fill(x, 3, 1, 58); g_.color(1);
    for (int k = 1; k <= 6; k++) { int tx = x - (int)dir * (2 + k * 3); for (int y = 4 + (k & 1); y < 60; y += 4) fill(tx, y, 1, 1); }   // dotted trail
    // viewfinder corners
    int L = ri(lerp(0, 9, e)) + ((int)(t_ / 500) & 1);
    fill(2, 2, L, 2); fill(2, 2, 2, L); fill(126 - L, 2, L, 2); fill(124, 2, 2, L);
    fill(2, 60, L, 2); fill(2, 62 - L, 2, L); fill(126 - L, 60, L, 2); fill(124, 62 - L, 2, L);
  }

  // ---------- 2. LOADING: eyes collapse into a comet spinner ----------
  void rLoading() {
    float e = sm(t_ / 350.0f);
    if (e < 0.97f) eyeBase(1 - e, 1 - e, 0, 0);
    float head = t_ * 0.0075f, R = 15 * e;
    for (int k = 0; k < 8; k++) {
      float a = head - k * 0.33f; int r = ri(3.4f - 0.42f * k), x = ri(64 + cosf(a) * R), y = ri(28 + sinf(a) * R);
      if (r >= 1) g_.disc(x, y, r); else if (k < 7) fill(x, y, 1, 1);
    }
    int dots = 1 + ((int)(t_ / 330) % 3);
    for (int k = 0; k < 3; k++) { int x = 56 + k * 8; if (k < dots) fill(x, 55, 3, 3); else fill(x + 1, 56, 1, 1); }
    if (e < 1) {}                                           // (dots appear instantly; spinner grows in)
  }

  // ---------- 3. WIFI: eyes move up, signal arcs fill; connected = happy eyes ----------
  void rWifi() {
    bool ok = a_ == 1;
    float m = sm(t_ / 350.0f); if (ok) m *= 1.0f - sm((t_ - (dur_ - 350)) / 350.0f);
    float cx0[2] = {38, 90};
    for (int i = 0; i < 2; i++) {
      float cx = lerp(cx0[i], cx0[i] + (i ? -4 : 4), m), cy = lerp(29, 12, m), w = lerp(26, 24, m), h = lerp(34, 14, m);
      eye(cx, cy, w, h, lerp(13, 7, m));
      if (ok && m > 0.5f) { g_.color(0); g_.disc(ri(cx), ri(cy) + 11, 11); g_.color(1); }   // happy "^" eyes
    }
    int level = ok ? 3 : ((int)(t_ / 280) % 4);
    bool flash = ok && t_ > 450 && t_ < 900 && ((int)(t_ / 110) & 1);
    float s = m;
    if (s > 0.05f) {
      int dr = ri(3 * s); if (dr < 1) dr = 1;
      if (!flash) g_.disc(64, 58, dr);
      for (int i = 0; i < 3; i++) if (i < level && !flash) arc(64, 58.0f, (11 + i * 10) * s, -2.18f, -0.96f, 12);
    }
  }

  // ---------- 4. HEARTBEAT: ECG line, then a beating heart ----------
  static float ecg(float p) {
    static const float X[] = {0, 14, 17, 20, 24, 26, 29, 32, 34, 42, 46, 50, 64}, Y[] = {0, 0, -3, 0, 0, 4, -22, 8, 0, 0, -5, 0, 0};
    p = fmodf(p, 64.0f); if (p < 0) p += 64;
    for (int i = 0; i < 12; i++) if (p <= X[i + 1]) return Y[i] + (Y[i + 1] - Y[i]) * (p - X[i]) / (X[i + 1] - X[i]);
    return 0;
  }
  void rHeart() {
    float t = t_;
    float flat = sm(t / 300.0f), back = sm((t - 3000) / 400.0f);
    float ek = (1 - flat) + back; if (ek > 1) ek = 1;
    if (ek > 0.07f) eyeBase(1, 1, 0, 0, ek);
    float phase2 = sm((t - 1500) / 350.0f);
    float baseY = lerp(31, 57, phase2), amp = lerp(1.0f, 0.38f, phase2);
    float head = t < 1500 ? 128.0f * t / 1450.0f : 400.0f;
    float shift = t < 1500 ? 0 : (t - 1500) * 0.09f;
    float hide = 1 - back;
    if (t >= 300 && hide > 0.02f) {
      int xs = (int)fmaxf(0.0f, head - 100), xe = (int)fminf(127.0f, head);
      int px = 0, py = 0;
      for (int x = xs; x <= xe; x++) {
        int y = ri(baseY + amp * ecg(x + shift));
        if (x > xs) { g_.line(px, py, x, y); g_.line(px, py + 1, x, y + 1); }
        px = x; py = y;
      }
    }
    if (t > 1500) {
      float grow = sm((t - 1500) / 300.0f) * (1 - back);
      float u = fmodf(t - 1500, 640.0f) / 640.0f, b = u < 0.12f ? u / 0.12f : expf(-(u - 0.12f) * 6.5f);
      int r = ri((7 + 6.5f * b) * grow);
      if (r >= 1) heart(64, 24, r);
    }
  }

  // ---------- 5. DIZZY: spiral eyes, wobbling head, orbiting stars ----------
  void spiral(float cx, float cy, float R, float rot, float turns) {
    int N = 46, px = 0, py = 0;
    for (int k = 0; k <= N; k++) {
      float a = rot + (float)k / N * turns * 6.28318f, r = R * k / N;
      int x = ri(cx + cosf(a) * r), y = ri(cy + sinf(a) * r);
      if (k) { g_.line(px, py, x, y); g_.line(px + 1, py, x + 1, y); }
      px = x; py = y;
    }
  }
  void rDizzy() {
    float t = t_;
    if (t < 250) { eyeBase(1, 1, 3 * sinf(t * 0.08f), 0); return; }
    float s = sm((t - 250) / 200.0f) * (1 - sm((t - 2250) / 200.0f));
    float dec = 1 - clamp01((t - 250) / 2100.0f);
    float sway = sinf(t * 0.006f) * 5 * dec;
    if (s > 0.03f) for (int i = 0; i < 2; i++) spiral((i ? 90 : 38) + sway, 29, 14 * s, t * 0.012f * (i ? 1 : -1), 2.4f);
    if (s > 0.5f) {
      for (int x = 50; x <= 78; x++) fill(x + ri(sway * 0.5f), 54 + ri(2 * sinf(x * 0.55f + t * 0.02f)), 1, 2);
      for (int k = 0; k < 3; k++) { float a = t * 0.006f + k * 2.094f; cross(ri(64 + cosf(a) * 32), ri(6 + sinf(a) * 3), 2); }
    }
    float eb = sm((t - 2250) / 200.0f);
    if (eb > 0.02f) { float bl = t > 2450 ? 1 - 0.9f * sinf(3.14159f * sm((t - 2450) / 350.0f)) : 1; eyeBase(eb, eb, 0, 0, bl); }
  }

  // ---------- 6. GLITCH: sliced, shifting eyes with static and dropouts ----------
  void rGlitch() {
    bool loop = dur_ == 0;
    float I = sm(t_ / 300.0f); if (!loop) I = fminf(I, 1 - sm((t_ - (dur_ - 450)) / 450.0f));
    int bk = (int)(t_ / 70);
    for (int i = 0; i < 2; i++) {
      if (i == 1 && hash(bk / 3 + 77) < 0.12f * I) continue;                         // the right eye drops out for a moment
      int cx = i ? 90 : 38, W = 26, H = 34, X = cx - W / 2, Y = 29 - H / 2;
      for (int j = 0; j < H; j++) {
        int y = Y + j, strip = y / 3, off = 0;
        float h1 = hash(bk * 131 + strip * 7 + i);
        if (h1 < 0.20f * I) off = ri((hash(bk * 17 + strip) - 0.5f) * 30 * I);
        else if (I > 0.3f && (bk & 1)) off = ((bk + i) & 1) ? 1 : -1;
        int in = inset(j, H, 13);
        fill(X + in + off, y, W - 2 * in, 1);
      }
    }
    g_.color(0);
    for (int k = 0; k < 2; k++) if (hash(bk * 5 + k) < 0.55f * I) fill(0, ri(hash(bk * 3 + k * 11) * 60), 128, 1 + (int)(hash(bk + k) * 3));
    g_.color(1);
    int n = ri(46 * I), fb = (int)(t_ / 45);
    for (int k = 0; k < n; k++) fill(ri(hash(fb * 97 + k) * 127), ri(hash(fb * 53 + k * 3) * 63), 1 + (k & 1), 1);
    if (I > 0.5f) for (int k = 0; k < 3; k++) fill(8 + k * 6, 58, 4, 1);                  // "no signal" dashes
  }

  // ---------- 7. SLEEP: CRT switch-off (eyes -> line -> dot -> black), hold, CRT switch-on ----------
  void crt(float x) {                                       // x = 0..ANIM_OFF_T = progress of the switch-off
    if (x < 600) {
      float u = sm(x / 600.0f);
      for (int i = 0; i < 2; i++) eye(i ? 90 : 38, 29, lerp(26, 32, u), lerp(34, 3, u), lerp(13, 1, u));
    } else if (x < 900) {
      float u = sm((x - 600) / 300.0f);
      for (int i = 0; i < 2; i++) { float cx = lerp(i ? 90 : 38, 64, u); fill(ri(cx - lerp(32, 3, u) / 2), 28, ri(lerp(32, 3, u)), 3); }
    } else if (x < 1150) {
      float u = (x - 900) / 250.0f;
      int w = u < 0.5f ? 3 : 1; fill(64 - w / 2, 28 + (3 - w) / 2, w, w);
    }
  }
  void rSleep() {
    if (sp_ == 0) crt(ps_);
    else if (sp_ == 2) crt(ANIM_OFF_T - ps_ * ANIM_OFF_T / ANIM_ON_T);
    else if (fmodf(ps_, 3200.0f) < 140) fill(63, 31, 2, 2);   // a tiny heartbeat pixel so you can tell it is alive
  }

  // ---------- 8. STARS: starry eyes, twinkles, big smile ----------
  void rStars() {
    float e = sm(t_ / 300.0f), o = sm((t_ - 2300) / 300.0f), m = e * (1 - o);
    if (m < 0.97f) { float k = 1 - m; eyeBase(k, k, 0, 0); }
    for (int i = 0; i < 2; i++) {
      float R = 17 * m * (1 + 0.14f * sinf(t_ * 0.013f + i * 1.7f));
      star4((i ? 90 : 38), 29, R, 0.12f * sinf(t_ * 0.006f + i));
    }
    for (int k = 0; k < 7; k++) {
      float ph = fmodf(t_ + k * 311.0f, 900.0f) / 900.0f, sz = sinf(ph * 3.14159f);
      int cyc = (int)((t_ + k * 311.0f) / 900.0f);
      int x = 4 + ri(hash(cyc * 13 + k * 7) * 119), y = 3 + ri(hash(cyc * 29 + k * 3) * 56);
      if (y > 18 && y < 44 && x > 18 && x < 110) continue;                                // keep the middle band clean for the eyes
      int r = ri(3 * sz * m); if (r >= 1) cross(x, y, r);
    }
    if (m > 0.2f) smile(64, 50, 11 * m, 5 * m);
  }

  // ---------- 9. PEEK: hides at the bottom, looks around, ducks, pops up ----------
  void rPeek() {
    float t = t_, dy, sq = 1, dx = 0, hk = 1;
    if (t < 500) dy = lerp(54, 38, 1 - powf(1 - t / 500.0f, 3));
    else if (t < 1500) { dy = 38; dx = 9 * sinf((t - 500) * 0.0065f); sq = 0.85f; }
    else if (t < 1750) dy = lerp(38, 56, sm((t - 1500) / 250.0f));
    else if (t < 2000) dy = 56;
    else if (t < 2500) { float u = (t - 2000) / 500.0f; dy = lerp(56, 0, backOut(u)); hk = 1 + 0.22f * sinf(3.14159f * sm(u)); }
    else { dy = 0; hk = 1 + 0.22f * (1 - sm((t - 2500) / 250.0f)); }
    if (t >= 2500 && t < 2750) hk = 1 + 0.22f * (1 - sm((t - 2500) / 250.0f)); else if (t >= 2750) hk = 1;
    eyeBase(1, sq, dx, dy, hk);
    if (t > 2150 && t < 2750) { fill(63, 3, 3, 8); fill(63, 13, 3, 3); }                  // "!"
  }

  // ---------- 10. CLOCK: digits roll in, colon blinks, digits roll out ----------
  void digit(int x, int y, int d) {
    static const uint8_t SEG[10] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F};   // bits a b c d e f g
    const int w = 18, h = 34, s = 4, hh = h / 2;
    uint8_t m = SEG[d % 10];
    if (m & 1)  fill(x + 2, y, w - 4, s);                    // a
    if (m & 2)  fill(x + w - s, y + 2, s, hh - 3);           // b
    if (m & 4)  fill(x + w - s, y + hh + 1, s, hh - 3);      // c
    if (m & 8)  fill(x + 2, y + h - s, w - 4, s);            // d
    if (m & 16) fill(x, y + hh + 1, s, hh - 3);              // e
    if (m & 32) fill(x, y + 2, s, hh - 3);                   // f
    if (m & 64) fill(x + 2, y + hh - 2, w - 4, s);           // g
  }
  void rClock() {
    float t = t_;
    float eIn = sm(t / 350.0f), eOut = sm((t - (dur_ - 350)) / 350.0f), ek = (1 - eIn) + eOut; if (ek > 1) ek = 1;
    if (ek > 0.05f) eyeBase(ek, ek, 0, 0);
    int hh = ((a_ % 24) + 24) % 24, mm = ((b_ % 60) + 60) % 60;
    int dg[4] = {hh / 10, hh % 10, mm / 10, mm % 10}, X[4] = {15, 38, 72, 95};
    for (int i = 0; i < 4; i++) {
      float in = sm((t - 250 - i * 110) / 350.0f), out = sm((t - (dur_ - 650) - i * 80) / 350.0f);
      int yoff = ri(-42 * (1 - in) + 42 * out);
      if (in > 0.01f && out < 0.99f) digit(X[i], 15 + yoff, dg[i]);
    }
    float cin = sm((t - 450) / 300.0f) * (1 - sm((t - (dur_ - 650)) / 250.0f));
    if (cin > 0.5f && (((int)(t / 500)) & 1) == 0) { fill(62, 24, 4, 4); fill(62, 36, 4, 4); }
  }

  // ---------- 11. ALARM: ringing bell with vibration marks ----------
  void bellPt(float ang, float s, float lx, float ly, int &wx, int &wy) {   // local bell coordinates -> screen
    float c = cosf(ang), sn = sinf(ang); lx *= s; ly = (ly + 2) * s;
    wx = ri(64 + lx * c - ly * sn); wy = ri(10 + lx * sn + ly * c);
  }
  void rAlarm() {
    float t = t_, m = sm(t / 300.0f); if (dur_ > 0) m *= 1 - sm((t - (dur_ - 300)) / 300.0f);
    if (m < 0.97f) { float k = 1 - m; eyeBase(k, k, 0, 0); }
    if (m < 0.05f) return;
    float cyc = fmodf(t, 900.0f), env = cyc < 650 ? 1.0f : 1.0f - (cyc - 650) / 250.0f;
    float ang = 0.36f * sinf(t * 0.032f) * env;
    int x0, y0, x1, y1, x2, y2;
    bellPt(ang, m, 0, 12, x0, y0); g_.disc(x0, y0, ri(11 * m));                                  // dome
    bellPt(ang, m, -11, 12, x0, y0); bellPt(ang, m, 11, 12, x1, y1); bellPt(ang, m, -17, 26, x2, y2); g_.tri(x0, y0, x1, y1, x2, y2);
    bellPt(ang, m, 17, 26, x0, y0); g_.tri(x1, y1, x0, y0, x2, y2);                              // skirt
    bellPt(ang, m, -19, 26, x0, y0); bellPt(ang, m, 19, 26, x1, y1); bellPt(ang, m, 19, 29, x2, y2); g_.tri(x0, y0, x1, y1, x2, y2);
    bellPt(ang, m, -19, 29, x1, y1); g_.tri(x0, y0, x2, y2, x1, y1);                             // rim
    bellPt(ang, m, 0, -1, x0, y0); g_.disc(x0, y0, ri(3 * m));                                   // knob
    bellPt(ang, m, 0, 0, x0, y0);
    int cx = ri(64 - sinf(ang * 2.2f) * 6 * m) , cy = ri(10 + (35) * m);
    g_.disc(cx, cy, ri(3 * m));                                                                   // clapper
    if (env > 0.5f && ((int)(t / 70) & 1)) {                                                      // vibration marks
      for (int sd = -1; sd <= 1; sd += 2) {
        int bx = 64 + sd * 27;
        g_.line(bx, 20, bx + sd * 5, 16); g_.line(bx - sd, 28, bx + sd * 6, 28); g_.line(bx, 36, bx + sd * 5, 40);
      }
    }
  }

  // eyes with a happy "^" look (black disc cuts the bottom)
  void happyEyes(float k, float dx, float dy) {
    for (int i = 0; i < 2; i++) {
      float cx = (i ? 90 : 38) + dx, cy = 28 + dy;
      eye(cx, cy, 28 * k, 30 * k, 13 * k);
      if (k > 0.5f) { g_.color(0); g_.disc(ri(cx), ri(cy) + ri(18 * k), ri(15 * k)); g_.color(1); }
    }
  }

  // ---------- 12. MIC: eyes up, voice bars that follow the loudness ----------
  void rMic() {
    float m = sm(t_ / 250.0f);
    for (int i = 0; i < 2; i++) eye(lerp(i ? 90 : 38, i ? 86 : 42, m), lerp(29, 12, m), lerp(26, 24, m), lerp(34, 16, m), lerp(13, 7, m));
    if (m < 0.1f) return;
    const int N = 17, bw = 4, gap = 3, x0 = (128 - (N * (bw + gap) - gap)) / 2;
    for (int i = 0; i < N; i++) {
      float env = 1.0f - fabsf((i - (N - 1) / 2.0f) / ((N - 1) / 2.0f)) * 0.55f;                       // louder in the middle
      float w = 0.5f + 0.5f * sinf(t_ * 0.011f * (1 + (i % 5) * 0.23f) + i * 1.7f);
      int h = 2 + ri((8 + 34 * lvl_) * env * (0.35f + 0.65f * w) * m);
      fill(x0 + i * (bw + gap), 45 - h / 2, bw, h);
    }
  }

  // ---------- 13. PING: "Hi ESP" heard - ripples leave the face, eyes pop ----------
  void ring(float r) {
    if (r < 3) return;
    g_.color(0); for (int k = -1; k <= 1; k++) arc(64, 29, r + k * 2, 0, 6.2832f, 56);
    g_.color(1); arc(64, 29, r, 0, 6.2832f, 56);
  }
  void rPing() {
    float t = t_, pop = sinf(3.14159f * sm(t / 350.0f));
    eyeBase(1 + 0.06f * pop, 1 + 0.22f * pop, 0, 0);
    for (int k = 0; k < 3; k++) { float u = (t - k * 180) / 650.0f; if (u > 0 && u < 1) ring(26 + 40 * (1 - powf(1 - u, 2))); }
    if (t > 850) { float b = sinf(3.14159f * sm((t - 850) / 150.0f)); eyeBase(1, 1, 0, 0, 1 - 0.9f * b); }
  }

  // ---------- 14. IDEA: looks up, a light bulb flickers on, rays ----------
  void rIdea() {
    float t = t_;
    float tilt = sm(t / 400.0f) * (1 - sm((t - 2200) / 400.0f));
    float aha = sm((t - 1300) / 250.0f) * (1 - sm((t - 2200) / 300.0f));
    eyeBase(1, lerp(1, 0.72f, tilt) + 0.2f * aha, 0, lerp(0, 8, tilt) - 4 * aha);
    if (t < 400 || t > 2300) return;
    float grow = sm((t - 400) / 300.0f) * (1 - sm((t - 2150) / 250.0f));
    bool on = t > 1300 || (t > 800 && ((int)((t - 800) / 90) & 1) == 0);
    int r = ri(8 * grow);
    if (r >= 2) {
      g_.disc(64, 10, r);
      if (!on) { g_.color(0); g_.disc(64, 10, r - 2); g_.color(1); }
      fill(62, 10 + r - 1, 5, 3); fill(61, 10 + r + 2, 7, 2);
      if (on) { g_.color(0); fill(62, 8, 1, 1); fill(66, 8, 1, 1); g_.line(62, 9, 63, 11); g_.line(66, 9, 65, 11); g_.color(1); }  // filament
    }
    if (t > 1300 && t < 2250) {
      float u = sm((t - 1300) / 250.0f) * (1 - sm((t - 2100) / 150.0f));
      for (int k = 0; k < 8; k++) {
        float a = k * 0.7854f + 0.39f; if (sinf(a) > 0.6f) continue;
        float r0 = 11 + 1, r1 = 11 + 5 * u + 2;
        int y0 = ri(10 + sinf(a) * r0), y1 = ri(10 + sinf(a) * r1);
        if (y1 < 1) { y1 = 1; if (y0 < 1) y0 = 1; }       // never shoot past the top row
        g_.line(ri(64 + cosf(a) * r0), y0, ri(64 + cosf(a) * r1), y1);
      }
    }
  }

  // ---------- 15. MUSIC: happy eyes bounce to the beat, notes float up ----------
  void note(int x, int y, int kind) {
    g_.disc(x, y, 2); g_.line(x + 2, y, x + 2, y - 9);
    if (kind == 0) { g_.line(x + 2, y - 9, x + 6, y - 6); g_.line(x + 2, y - 8, x + 6, y - 5); }
    else { g_.disc(x + 8, y - 2, 2); g_.line(x + 10, y - 2, x + 10, y - 11); g_.line(x + 2, y - 9, x + 10, y - 11); g_.line(x + 2, y - 8, x + 10, y - 10); }
  }
  void rMusic() {
    float t = t_, inn = sm(t / 300.0f), out = dur_ > 0 ? sm((t - (dur_ - 350)) / 350.0f) : 0.0f, m = inn * (1 - out);
    float beat = fabsf(sinf(t * 0.0072f));                                 // ~2.3 hits per second
    happyEyes(1, 5 * sinf(t * 0.0036f) * m, -4 * beat * m);
    if (m < 0.9f) { /* crossfade: nothing extra */ }
    for (int k = 0; k < 4; k++) {
      float ph = fmodf(t + k * 450.0f, 1800.0f) / 1800.0f; if (t < 300) continue;
      int side = (k & 1), x = (side ? 108 : 8) + ri(5 * sinf(ph * 9 + k)), y = 60 - ri(58 * ph);
      if (y < 12 || y > 61) continue;                  // full note height must fit
      if (ph < 0.12f || ph > 0.9f) { g_.disc(x, y, 1); continue; }
      note(x, y, k >> 1);
    }
  }

  // ---------- 16. CONFETTI: popper bursts, confetti falls, happy eyes ----------
  void rConfetti() {
    float t = t_, e = sm((t - 250) / 250.0f) * (1 - sm((t - 3300) / 300.0f));
    if (e < 0.97f) eyeBase(1 - e, 1 - e, 0, 0);
    if (e > 0.05f) happyEyes(e, 0, 0);
    if (t < 520) {                                                          // popper bursts from both bottom corners
      float u = t / 520.0f;
      for (int c = 0; c < 2; c++) for (int k = 0; k < 7; k++) {
        float a = (c ? 3.14159f + 0.25f + k * 0.18f : -0.25f - k * 0.18f), r = 8 + 50 * (1 - powf(1 - u, 2)) * (0.6f + 0.1f * k);
        int x = ri((c ? 127 : 0) + cosf(a) * r), y = ri(63 + sinf(a) * r);
        fill(x, y, 2, 2);
      }
    }
    for (int k = 0; k < 46; k++) {
      float t0 = 250 + hash(k * 7 + 1) * 900.0f, v = 0.022f + hash(k * 7 + 2) * 0.03f;
      if (t < t0) continue;
      float y = -4 + v * (t - t0), x = hash(k * 7 + 3) * 127.0f + 5 * sinf((t - t0) * 0.005f + k);
      if (y > 63 || y < 0) continue;
      int sz = 2, xi = ri(x), yi = ri(y);
      if (k & 1) fill(xi, yi, sz + 1, sz); else fill(xi, yi, sz, sz + 1);
    }
    if (e > 0.5f) smile(64, 50, 11 * e, 5 * e);
  }

  // ---------- 17. HOURGLASS: eyes -> hourglass, sand drains ----------
  void rHourglass() {
    float t = t_, m = sm(t / 350.0f) * (1 - sm((t - 2250) / 350.0f));
    if (m < 0.97f) eyeBase(1 - m, 1 - m, 0, 0);
    if (m < 0.05f) return;
    float lvl = clamp01((t - 450) / 1600.0f);                                // 0 = full on top, 1 = all at the bottom
    const int cx = 64, top = 6, mid = 31, bot = 56, hw = 15;
    int ytop = ri(lerp(31, top, m)), ybot = ri(lerp(31, bot, m));
    for (int y = ytop; y < mid; y++) {                                       // upper bulb (wide at the top)
      float f = (float)(mid - y) / (mid - top); int w = ri(hw * f * m + 1);
      bool sand = f < (1 - lvl) * 0.92f + 0.04f && lvl < 1;
      int ww = w;
      fill(cx - ww, y, 2, 1); fill(cx + ww - 1, y, 2, 1);
      if (sand) fill(cx - ww + 2, y, 2 * ww - 3, 1);
    }
    for (int y = mid; y <= ybot; y++) {                                      // lower bulb
      float f = (float)(y - mid) / (bot - mid); int w = ri(hw * f * m + 1);
      bool sand = f > 1 - lvl * 0.9f - 0.02f && lvl > 0;
      fill(cx - w, y, 2, 1); fill(cx + w - 1, y, 2, 1);
      if (sand) fill(cx - w + 2, y, 2 * w - 3, 1);
    }
    fill(cx - hw - 3, ytop - 2, 2 * hw + 6, 2); fill(cx - hw - 3, ybot + 1, 2 * hw + 6, 2);
    if (lvl > 0 && lvl < 1) for (int y = mid; y < ybot - ri(lvl * 12); y += 2) fill(cx, y, 1, 1);   // falling stream
  }

  // ---------- 18. GEARS: two meshing gears while in setup mode ----------
  void gear(float cx, float cy, float R, int teeth, float rot) {
    g_.disc(ri(cx), ri(cy), ri(R));
    for (int k = 0; k < teeth; k++) {
      float a = rot + k * 6.28318f / teeth; int x = ri(cx + cosf(a) * (R + 1.5f)), y = ri(cy + sinf(a) * (R + 1.5f));
      g_.disc(x, y, 2);
    }
    g_.color(0); g_.disc(ri(cx), ri(cy), ri(R * 0.45f)); g_.color(1); g_.disc(ri(cx), ri(cy), ri(R * 0.18f));
  }
  void rGears() {
    float m = sm(t_ / 350.0f);
    if (m < 0.97f) eyeBase(1 - m, 1 - m, 0, 0);
    if (m < 0.05f) return;
    float r = t_ * 0.0022f;
    gear(46, 29, 15 * m, 10, r);
    gear(46 + 24 * m, 29 + 11 * m, 10 * m, 7, -r * 10.0f / 7.0f + 0.3f);
    gear(92, 30, 7 * m, 6, r * 2.0f);
    int dots = 1 + ((int)(t_ / 400) % 3);
    for (int k = 0; k < 3; k++) fill(100 + k * 6, 52, 2, 2 + (k < dots ? 1 : -1));
  }

  // ---------- 19. BORED: half-closed eyes roll around, a sigh, thought dots ----------
  // 3.6 s of rain: drops fall, splash on the floor, the eyes squint and follow the
  // nearest drop. Pure easing on the real dt (t_ comes from tick()).
  void rRain() {
    float t = t_;
    float squint = sm(t / 300.0f) * (1 - sm((t - 3200) / 400.0f));
    float look = sinf(t * 0.0016f);
    eyeBase(1, 1 - 0.18f * squint, look * 3.0f, 2.0f * squint);
    fill(0, 52, 128, 1);                                                   // floor line
    for (int i = 0; i < 14; i++) {
      float speed = 0.16f + 0.10f * hash(i * 7 + 1);                        // px per ms
      float x = 6 + hash(i * 13 + 3) * 116.0f + sinf(t * 0.002f + i) * 1.5f;
      float y = fmodf(hash(i * 29 + 5) * 60.0f + t * speed, 60.0f);
      if (y > 52) continue;
      int len = 3 + (int)(hash(i * 3) * 3.0f);
      for (int k = 0; k < len; k++) {
        int yy = ri(y) + k;
        if (yy < 52) g_.px(ri(x) + (int)(k * 0.35f), yy);
      }
      if (y > 46.0f) {                                                      // splash ring
        int r = ri((y - 46.0f) * 0.9f) + 1;
        g_.px(ri(x) - r, 52); g_.px(ri(x) + r, 52);
        if (r > 1) { g_.px(ri(x) - r + 1, 53); g_.px(ri(x) + r - 1, 53); }
      }
    }
  }
  // 1.8 s greeting: the eyes blink alternately and a small hand waves in the corner.
  void rWave() {
    float t = t_;
    float in = sm(t / 220.0f) * (1 - sm((t - 1500) / 300.0f));
    float l  = sinf(3.14159f * clamp01((t - 200) / 260.0f));              // left eye closes and reopens
    float r  = sinf(3.14159f * clamp01((t - 700) / 260.0f));              // then the right one
    eye((38) + 3 * in, 29, 26, 34 * (1 - 0.85f * l), 13);
    eye((90) - 3 * in, 29, 26, 34 * (1 - 0.85f * r), 13);
    if (in < 0.4f) return;
    int hx = 104, hy = 46 + ri(4 * sinf(t * 0.012f));                      // hand
    g_.disc(hx, hy, 4 + (int)(2 * in));
    for (int a = 0; a < 3; a++) {
      float ang = -1.9f + a * 0.35f + 0.35f * sinf(t * 0.012f);
      int x0 = hx + ri(5 * cosf(ang)), y0 = hy + ri(5 * sinf(ang));
      int x1 = hx + ri(11 * cosf(ang)), y1 = hy + ri(11 * sinf(ang));
      g_.line(x0, y0, x1, y1);
    }
  }
  // Last seconds of a timer: one big digit per second, a progress bar underneath.
  void rCountdown() {
    float t = t_;
    float pop = backOut(t / 260.0f);
    int n = a_ > 0 ? (a_ > 9 ? 9 : a_) : 3;
    const int bw = 22, bh = 34;
    int x = 64 - bw / 2, y = 4 + ri((1 - pop) * 10);
    // digit built from 7 segments so nothing leaves the screen
    static const unsigned char SEG[10] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F};
    unsigned char m = SEG[n % 10];
    int th = 5;
    if (m & 0x01) fill(x, y, bw, th);                    // a
    if (m & 0x02) fill(x + bw - th, y, th, bh / 2);       // b
    if (m & 0x04) fill(x + bw - th, y + bh / 2, th, bh / 2);   // c
    if (m & 0x08) fill(x, y + bh - th, bw, th);          // d
    if (m & 0x10) fill(x, y + bh / 2, th, bh / 2);        // e
    if (m & 0x20) fill(x, y, th, bh / 2);                // f
    if (m & 0x40) fill(x, y + bh / 2 - th / 2, bw, th);  // g
    int w = 128 - 2 * 10;
    fill(10, 58, w, 3);
    float k = clamp01(t / 1000.0f);
    g_.color(0); fill(12, 59, ri((w - 4) * (1 - k)), 1); g_.color(1);
  }
  void rBored() {
    float t = t_;
    float roll = sm((t - 300) / 250.0f) * (1 - sm((t - 2600) / 400.0f));
    float a = (t - 300) * 0.0042f;
    float sy = 1 - 0.22f * sm(t / 400.0f) * (1 - sm((t - 3300) / 400.0f));
    eyeBase(1, sy, 7 * cosf(a) * roll, 3 * sm(t / 400.0f) * (1 - sm((t - 3300) / 400.0f)) + 4 * sinf(a) * roll);
    float mk = sm(t / 400.0f) * (1 - sm((t - 3300) / 400.0f));
    if (mk > 0.5f) fill(54, 55, 20, 2);                                                      // flat mouth
    for (int k = 0; k < 3; k++) if (t > 2400 + k * 350 && t < 3600) { int r = 1 + k; g_.disc(98 + k * 8, 14 - k * 4, r); }
  }
};

/* While the fixed alarm rings, its looping animation has priority: wake-word,
   listening or thinking events must not hide it. Call once per UI frame before tick(). */
template <class G>
inline void keepAlarmAnim(Anim<G> &anim, bool alarmRinging) {
  if (alarmRinging && anim.id() != AN_ALARM) anim.trigger(EV_TIMER, 1);
}
