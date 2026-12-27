// SPDX-License-Identifier: GPL-3.0-or-later
#include <string>
#include <vector>
#include <atomic>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <stdio.h>
#include <math.h>
#include <time.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "nvs_flash.h"
#include "esp_timer.h"
#include "esp_heap_caps.h"
#include "esp_psram.h"
#include "esp_system.h"
#include "esp_ota_ops.h"
#include "esp_attr.h"
#include "esp_log.h"

#include "config.h"
#include "gfx.h"
#include "eyes.h"
#include "textutil.h"
#include "display.h"
#include "audio.h"
#include "net.h"
#include "portal.h"
#include "webserver.h"
#include "freertos/semphr.h"
#include "ai.h"
#include "confirm.h"
#include "intent.h"
#include "assist.h"
#include "weather_net.h"
#include "cam.h"
#include "thermal.h"
#include "behavior.h"
#include "overlay.h"
#include "ota.h"
#include "anim_pack.h"
#include "mem.h"
#include "rtos_guard.h"
#include "power.h"
#include "hud.h"
#include "telemetry.h"
#include "remote.h"

static const char *MOOD_NAMES_15[15] = {
  "neutral", "happy", "sad", "think", "angry", "sleepy", "love", "surprised", "wink",
  "cool", "dizzy", "shy", "excited", "party", "cyber"
};

static const char *moodNameFromId(uint8_t id) {
  return (id < 15) ? MOOD_NAMES_15[id] : "neutral";
}

static uint8_t moodIdFromName(const char *name) {
  if (!name || !name[0]) return 0;
  for (uint8_t i = 0; i < 15; i++) {
    if (strcasecmp(name, MOOD_NAMES_15[i]) == 0) return i;
  }
  return 0;
}

static Expr exprFromMoodName(const char *name) {
  return exprFromName(name);
}

static const char *TAG = "deskbot";
#define BOOT_GPIO GPIO_NUM_0

static deskbot_cfg_t cfg;
static Gfx gfx;
static Eyes<Gfx> eyes(gfx, 7);

/* ---- power / pacing / render health ------------------------------------- */
static power_state_t s_power;
static TaskHandle_t hUi = nullptr, hMic = nullptr, hAsk = nullptr;
static std::atomic<bool> webActivity{false};   /* panel touched: wake the panel  */
static volatile uint32_t fpsNow = 0;           /* measured render rate (httpd reads it) */
static volatile uint32_t framesTotal = 0, framesSkipped = 0;
static volatile int32_t  timerLeftS = -1;      /* exposed to HUD + telemetry     */               /* exposed to HUD + telemetry     */

// ---- animation pack (anim_pack.h): other tasks only post an event, the UI loop plays it ----
static Anim<Gfx> anim(gfx);
/* Any task (mic, ask worker, httpd) may post an animation event; the UI loop is
   the only consumer. A critical section keeps the event + its two arguments
   from being torn or mixed when two posts land in the same frame. */
static portMUX_TYPE animMux = portMUX_INITIALIZER_UNLOCKED;
static volatile int pendEv = 0, pendA = 0, pendB = 0;   // only touched under animMux
static std::atomic<bool> visionBusy{false};
static std::atomic<bool> silentWakeReq{false}; // "Hi ESP" heard, then silence: answered offline with time / IP
static volatile int32_t timerAtSec = 0;      // uptime second when the timer ends, 0 = none (32-bit so reads/writes are atomic)
static int64_t timerRingUntil = 0;

// ---- fixed clock alarm (persisted in NVS; rings for at most 60 s) ----
static SemaphoreHandle_t alarmMux = nullptr;   // serializes alarm state + NVS writes
static std::atomic<bool> alarmEnabled{false}, alarmDaily{true};
static std::atomic<int> alarmHour{0}, alarmMinute{0}, alarmLastDay{0};
/* Ring deadline is a 64-bit uptime timestamp shared by several tasks. The
   32-bit core has no lock-free 64-bit atomics, so it is a plain int64_t
   guarded by a spinlock (same pattern as bootListenUntil). 0 = not ringing. */
static portMUX_TYPE alarmRingMux = portMUX_INITIALIZER_UNLOCKED;
static int64_t alarmRingUntil = 0;
static inline bool alarmRingActive(int64_t now) {
  taskENTER_CRITICAL(&alarmRingMux);
  int64_t until = alarmRingUntil;
  taskEXIT_CRITICAL(&alarmRingMux);
  return until > now;
}
static inline void alarmRingStart(int64_t until) {
  taskENTER_CRITICAL(&alarmRingMux);
  alarmRingUntil = until;
  taskEXIT_CRITICAL(&alarmRingMux);
}
static inline void alarmRingStop(void) {
  taskENTER_CRITICAL(&alarmRingMux);
  alarmRingUntil = 0;
  taskEXIT_CRITICAL(&alarmRingMux);
}
/* Returns true when the deadline just expired (and clears it). */
static inline bool alarmRingPoll(int64_t now, int64_t *untilOut) {
  bool expired = false;
  taskENTER_CRITICAL(&alarmRingMux);
  int64_t until = alarmRingUntil;
  if (until != 0 && now >= until) {
    alarmRingUntil = 0;
    until = 0;
    expired = true;
  }
  taskEXIT_CRITICAL(&alarmRingMux);
  if (untilOut) *untilOut = until;
  return expired;
}
static inline void postAnim(AnimEvent e, int a = 0, int b = 0) {
  taskENTER_CRITICAL(&animMux);
  pendA = a;
  pendB = b;
  pendEv = (int)e;
  taskEXIT_CRITICAL(&animMux);
}

static inline bool takeAnimEvent(int *ev, int *a, int *b) {
  taskENTER_CRITICAL(&animMux);
  *ev = pendEv;
  *a  = pendA;
  *b  = pendB;
  pendEv = 0;
  taskEXIT_CRITICAL(&animMux);
  return *ev != 0;
}

// ---- API economy: noise / clicks never reach the cloud, and requests are counted per day ----
static std::atomic<int> quotaCount{0};   // read by the ask worker while the UI loop writes it
static int quotaDay = -1;
static int quotaToday() { int d = 0, mo = 0; return net_time(nullptr, nullptr, &d, &mo, nullptr) ? mo * 40 + d : -1; }

static int16_t *pcm = nullptr;
static int maxSamples = RATE * MAX_SECONDS;
static float noiseFloor = 400.0f;

static std::atomic<bool> micListening{false};
static std::atomic<bool> utterReady{false};
static std::atomic<int>  utterN{0};
/* bootListenUntil is an int64_t written by the UI loop and read by micTask:
   a 64-bit load/store is not atomic on the 32-bit core, so both sides go
   through this critical section (a torn read would make the mic record or
   ignore the request at random). */
static portMUX_TYPE listenMux = portMUX_INITIALIZER_UNLOCKED;
static int64_t bootListenUntil = 0;
static inline void bootListenSet(int64_t until) {
  taskENTER_CRITICAL(&listenMux);
  bootListenUntil = until;
  taskEXIT_CRITICAL(&listenMux);
}
static inline bool bootListenActive(int64_t now) {
  taskENTER_CRITICAL(&listenMux);
  bool on = bootListenUntil != 0 && now < bootListenUntil;
  taskEXIT_CRITICAL(&listenMux);
  return on;
}
static inline void bootListenConsume(void) { bootListenSet(0); }

static std::atomic<bool> askBusy{false}, askDone{false}, askFailed{false};
static std::string shownText, mood = "neutral";
static std::vector<std::string> subLines;
static size_t subPage = 0;
static int64_t subT = 0;
static std::atomic<bool> subOn{false};
static int64_t greetUntil = 0;
static int64_t waveCooldown = 0;
static int64_t manualMoodUntil = 0;
static std::string activeFace = "neutral";
static bool gCamReady = false;
static bool gMicReady = false;
static SemaphoreHandle_t stateMux = nullptr;
static SemaphoreHandle_t askSem = nullptr;
static bool askWorkerReady = false;
static std::atomic<bool> askIsVoice{false};
static std::atomic<int>  askVoiceSamples{0};
static std::string askTextReq;
static std::string webMoodReq, webSubReq, webSubMood, webChatReq;
/* Remote (MQTT) chat: AI only + read-only clock, never local state/hardware
   intents. The id is kept by the UI loop until the ask worker finishes so the
   answer can be published on the /resp topic. */
static std::atomic<bool> askRemoteOnly{false};
static std::string remoteChatId;
static bool remoteChatActive = false;
static std::atomic<bool> webWakeReq{false}, webShowIpReq{false};
static std::atomic<int> webAnimReq{-1};
static std::atomic<bool> modelDetectReq{false};
static std::atomic<bool> modelDetectBusy{false};   // TLS model probe counts as AI load for MQTT RAM priority
static std::atomic<bool> webEyesDirty{false};
static deskbot_eyes_cfg_t webEyesReq = {0.0f, 0.0f, 1.0f, 1.0f, 1.0f, true, false};

#define RTC_STAGE_MAGIC 0xDB07BEEFu
RTC_NOINIT_ATTR static uint32_t rtcStageMagic;
RTC_NOINIT_ATTR static char rtcStage[32];
static char lastCrashStage[32] = "";
static portMUX_TYPE stageMux = portMUX_INITIALIZER_UNLOCKED;
static inline void setStage(const char *s) {
  if (!s) return;
  /* UI, mic and ask tasks all update this crash breadcrumb; an interleaved
     strncpy could leave the next boot with a splicing of two stage names. */
  taskENTER_CRITICAL(&stageMux);
  rtcStageMagic = RTC_STAGE_MAGIC;
  strncpy(rtcStage, s, sizeof(rtcStage) - 1);
  rtcStage[sizeof(rtcStage) - 1] = '\0';
  taskEXIT_CRITICAL(&stageMux);
}

static int64_t nowMs() { return esp_timer_get_time() / 1000; }

static void showStatus(const char *a, const char *b = "", const char *c = "") {
  ESP_LOGI(TAG, "[status] %s | %s | %s", a, b, c);
  if (!display_ok()) return;
  gfx.clear();
  gfx.text(0, 6, a);
  gfx.text(0, 20, b);
  gfx.text(0, 34, c);
  display_flush(gfx.fb, true);
}

static std::atomic<bool> subtitleFresh{false};   // a new subtitle arrived: UI loop wakes a sleeping robot so it can be read
static std::atomic<uint32_t> noWakeUntilMs{0};   // a sleep order's own "Noapte buna!" subtitle must not wake it (wrap-safe ms)
static void setSubtitle(const std::string &raw) {
  subtitleFresh = !raw.empty();
  subLines = wrap_lines(raw, 21);
  subPage = 0;
  subT = nowMs();
  subOn = !subLines.empty();
}

static void drawSubtitle(int64_t now) {
  if (!subOn) { eyes.setCompact(false); return; }
  eyes.setCompact(true);
  if (now - subT > 4000) {
    subT = now;
    subPage++;
    if (subPage * 2 >= subLines.size()) { subOn = false; return; }
  }
  for (int l = 0; l < 2 && subPage * 2 + l < subLines.size(); l++) {
    const std::string &ln = subLines[subPage * 2 + l];
    int x = (128 - (int)ln.size() * 6) / 2;
    if (x < 0) x = 0;
    gfx.text(x, 47 + l * 9, ln.c_str());
  }
  if ((subPage + 1) * 2 < subLines.size()) { gfx.color(1); gfx.px(126, 62); }
}

// WiFi animation while the robot connects at boot (the UI loop does not run yet)
static std::atomic<bool> bootAnimRun{false}, bootAnimDone{true};
static void bootAnimTask(void *) {
  while (bootAnimRun) {
    anim.tick((uint32_t)nowMs());
    if (anim.active()) { anim.render(); display_flush(gfx.fb, false); }
    vTaskDelay(pdMS_TO_TICKS(25));
  }
  bootAnimDone = true;
  vTaskDelete(nullptr);
}

// true only if the recording is long enough and really contains speech (at least one block clearly above the noise floor)
static bool utteranceWorthSending(const int16_t *p, int n) {
  if (!p || n < RATE * 4 / 10) return false;
  float mx = 0;
  for (int i = 0; i + 320 <= n; i += 320) {
    long s = 0;
    for (int k = 0; k < 320; k += 2) s += p[i + k] < 0 ? -p[i + k] : p[i + k];
    float m = (float)s / 160.0f;
    if (m > mx) mx = m;
  }
  return mx > noiseFloor * 2.5f + 200.0f;
}

static void quotaAdd(int delta) {
  if (delta <= 0) return;
  int today = quotaToday();
  bool dayChanged = (today >= 0 && today != quotaDay);
  if (dayChanged) { quotaDay = today; quotaCount = 0; }
  if (quotaCount > 1000000 - delta) quotaCount = 1000000;
  else quotaCount += delta;
  /* NVS writes wear the flash, and the counter changes on every answer: persist
     at most once a minute (and always when the day rolls over). A power cut can
     only lose the last minute of an informational counter. */
  static int64_t lastFlushMs = 0;
  int64_t now = esp_timer_get_time() / 1000;
  if (dayChanged || now - lastFlushMs > 60000) {
    lastFlushMs = now;
    if (config_begin_batch()) {
      config_set_int_batch("qday", quotaDay);
      config_set_int_batch("qcnt", quotaCount);
      config_commit_batch();
    } else {
      /* the panel owns the batch: persist with our own committed handle
         instead of silently losing the counter update */
      config_set_int("qday", quotaDay);
      config_set_int("qcnt", quotaCount);
    }
  }
}

// setup portal with the "gears" animation on the OLED (portal_run never returns)
static void runPortal(const char *why) {
  showStatus("WiFi: Deskbot-Setup", "http://192.168.4.1");
  vTaskDelay(pdMS_TO_TICKS(2500));
  if (display_ok() && bootAnimDone) {
    bootAnimRun = true; bootAnimDone = false;
    anim.trigger(EV_SETUP);
    if (xTaskCreate(bootAnimTask, "banim", 6144, nullptr, 1, nullptr) != pdPASS) { bootAnimRun = false; bootAnimDone = true; }
  }
  portal_run(why);
}

static bool bootHeld(int ms) {
  if (gpio_get_level(BOOT_GPIO) != 0) return false;
  int64_t t0 = nowMs();
  while (gpio_get_level(BOOT_GPIO) == 0) {
    if (nowMs() - t0 > ms) return true;
    vTaskDelay(pdMS_TO_TICKS(20));
  }
  return false;
}

static void copyCfgSafe(deskbot_cfg_t *out);

static void micTask(void *) {
  int chunk = wake_chunk();
  size_t wbytes = (size_t)chunk * sizeof(int16_t);
  size_t alignBytes = (wbytes + 15u) & ~15u;
  int16_t *wbuf = (int16_t *)heap_caps_aligned_alloc(16, alignBytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  if (!wbuf) wbuf = (int16_t *)heap_caps_aligned_alloc(16, alignBytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!wbuf) wbuf = (int16_t *)malloc(wbytes);
  bool resume = true;
  bool wbufLogged = false;
  bool pcmLogged = false;

  for (;;) {
    if (!pcm) {
      pcm = (int16_t *)mem::alloc((size_t)maxSamples * sizeof(int16_t));
      if (!pcm && maxSamples > RATE * 2) {
        maxSamples = RATE * 2;
        pcm = (int16_t *)mem::alloc((size_t)maxSamples * sizeof(int16_t));
      }
      if (!pcm) {
        if (!pcmLogged) { pcmLogged = true; ESP_LOGE(TAG, "fara buffer PCM (%d B)", (int)((size_t)maxSamples * sizeof(int16_t))); }
        vTaskDelay(pdMS_TO_TICKS(100));
        continue;
      }
    }
    if (!wbuf) {
      /* Allocation can fail transiently during boot (TLS/JPEG pressure):
         retry instead of leaving the microphone dead for the whole session. */
      wbuf = (int16_t *)heap_caps_aligned_alloc(16, alignBytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
      if (!wbuf) wbuf = (int16_t *)heap_caps_aligned_alloc(16, alignBytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
      if (!wbuf) wbuf = (int16_t *)malloc(wbytes);
      if (!wbuf) {
        if (!wbufLogged) { wbufLogged = true; ESP_LOGE(TAG, "fara buffer wake word (%u B)", (unsigned)wbytes); }
        vTaskDelay(pdMS_TO_TICKS(100));
        continue;
      }
    }
    if (askBusy || utterReady) { vTaskDelay(pdMS_TO_TICKS(20)); resume = true; continue; }

    int wakeMode;
    { deskbot_cfg_t c; copyCfgSafe(&c); wakeMode = c.wake; }   /* the panel task may change it at any time */
    int64_t now = nowMs();
    if (bootListenActive(now)) {
      bootListenConsume();
      postAnim(EV_WAKEWORD);
      setStage("AUDIO_REC");
      micListening = true;
      behavior_on_mic_trigger();
      cam_pause_presence(true);
      audio_reset();                       /* drain stale DMA, reset DC/AGC */
      int n = audio_record(pcm, maxSamples, 5000, &noiseFloor);
      micListening = false;
      bool worth = (n > RATE / 3 && utteranceWorthSending(pcm, n));
      /* Keep the camera parked while the ask worker uploads the utterance,
         exactly like the wake-word path. */
      cam_pause_presence(worth);
      if (worth) { utterN = n; utterReady = true; }
      setStage("IDLE");
      resume = true;
      continue;
    }

    if (wakeMode == 1) {
      vTaskDelay(pdMS_TO_TICKS(20));
      resume = true;
      continue;
    }

    if (wakeMode == 0) {
      if (resume) { for (int i = 0; i < 3; i++) audio_read(wbuf, chunk); resume = false; }
      float lvl = audio_read(wbuf, chunk);
      if (lvl < 0) { vTaskDelay(pdMS_TO_TICKS(20)); continue; }
      noiseFloor += (lvl - noiseFloor) * 0.01f;
      setStage("WAKE_DETECT");
      if (wake_detect(wbuf)) {
        setStage("WAKE_HIT");
        ESP_LOGI(TAG, "Wake word 'Hi ESP' detectat!");
        postAnim(EV_WAKEWORD);
        micListening = true;
        behavior_on_mic_trigger();
        cam_pause_presence(true);
        setStage("AUDIO_REC");
        audio_reset();
        int n = audio_record(pcm, maxSamples, 5000, &noiseFloor);
        micListening = false;
        bool worth = (n > RATE / 3 && utteranceWorthSending(pcm, n));
        /* only a real utterance keeps presence paused; a cough/loud noise used
           to leave the camera paused until the next successful AI round-trip */
        cam_pause_presence(worth);
        /* publish the sample count BEFORE the ready flag: the UI must never
           hand the worker an old/zero utterance length */
        if (worth) { utterN = n; utterReady = true; }
        else if (n <= RATE / 3) silentWakeReq = true;
        setStage("IDLE");
        resume = true;
      } else {
        setStage("IDLE");
      }
      vTaskDelay(pdMS_TO_TICKS(2));
      continue;
    }

    /* always-listening mode: expose the same UI/behavior state as the wake path */
    micListening = true;
    behavior_on_mic_trigger();
    cam_pause_presence(true);
    setStage("AUDIO_REC");
    audio_reset();
    int n = audio_record(pcm, maxSamples, 4000, &noiseFloor);
    micListening = false;
    bool worth = (n > RATE / 3 && utteranceWorthSending(pcm, n));
    cam_pause_presence(worth);
    if (worth) { utterN = n; utterReady = true; }
    setStage("IDLE");
  }
}

static void copyCfgSafe(deskbot_cfg_t *out) {
  if (!out) return;
  MutexGuard lock(stateMux);
  *out = cfg;
}

// ---- fixed alarm helpers ----
static void alarmLock() { if (alarmMux) xSemaphoreTake(alarmMux, portMAX_DELAY); }
static void alarmUnlock() { if (alarmMux) xSemaphoreGive(alarmMux); }

static fixed_alarm_t alarmSnapshot() {
  fixed_alarm_t a{};
  a.enabled = alarmEnabled.load();
  a.daily = alarmDaily.load();
  a.hour = (uint8_t)alarmHour.load();
  a.minute = (uint8_t)alarmMinute.load();
  a.last_day = (int32_t)alarmLastDay.load();
  return a;
}

static void alarmStoreLocked(const fixed_alarm_t &a) {
  alarmEnabled.store(a.enabled);
  alarmDaily.store(a.daily);
  alarmHour.store((int)a.hour);
  alarmMinute.store((int)a.minute);
  alarmLastDay.store((int)a.last_day);
}

static void alarmPersistLocked(const fixed_alarm_t &a) {
  bool ok = true;
  if (config_begin_batch()) {
    ok = config_set_int_batch("alarm_on", a.enabled ? 1 : 0) && ok;
    ok = config_set_int_batch("alarm_hr", (int)a.hour) && ok;
    ok = config_set_int_batch("alarm_min", (int)a.minute) && ok;
    ok = config_set_int_batch("alarm_daily", a.daily ? 1 : 0) && ok;
    ok = config_set_int_batch("alarm_last", (int)a.last_day) && ok;
    ok = config_set_int_batch("alarm_date", (int)a.date_key) && ok;
    ok = config_commit_batch() && ok;
  } else {
    ok = config_set_int("alarm_on", a.enabled ? 1 : 0) && ok;
    ok = config_set_int("alarm_hr", (int)a.hour) && ok;
    ok = config_set_int("alarm_min", (int)a.minute) && ok;
    ok = config_set_int("alarm_daily", a.daily ? 1 : 0) && ok;
    ok = config_set_int("alarm_last", (int)a.last_day) && ok;
    ok = config_set_int("alarm_date", (int)a.date_key) && ok;
  }
  if (!ok) ESP_LOGW(TAG, "Alarma: scrierea in NVS a esuat");
}

static bool alarmHandleCommand(const std::string &heard, std::string &outText, std::string &outMood) {
  assist_cmd_t ac = assist_parse(heard.c_str());
  int64_t now = nowMs();
  if (ac.kind == ASSIST_NONE) {
    if (ac.bad_time) {
      outText = "Ora nu e valida. Spune: pune alarma la 7:30.";
      outMood = "think";
      return true;
    }
    if (alarmRingActive(now) && assist_ring_stop_phrase(heard.c_str())) {
      alarmRingStop();
      outText = "Alarma oprita."; outMood = "neutral";
      return true;
    }
    return false;
  }
  if (ac.kind == ASSIST_WEATHER) return false;

  if (ac.kind == ASSIST_ALARM_SET) {
    time_t tt = time(NULL);
    struct tm lt;
    if (tt < 1700000000 || localtime_r(&tt, &lt) == nullptr) {
      outText = "Nu stiu ora. Alarma nu a fost pusa."; outMood = "sad";
      return true;
    }
    int32_t dayKey = alarm_day_key(lt.tm_year + 1900, lt.tm_mon + 1, lt.tm_mday);
    /* Tomorrow is a CALENDAR date, not "now + 86 400 s": on the night the clocks
       go back (25 Oct 2026 in EET) the sum lands at 23:30 the same day and
       "maine" would target today. */
    int nY = 0, nM = 0, nD = 0;
    alarm_next_date(lt.tm_year + 1900, lt.tm_mon + 1, lt.tm_mday, &nY, &nM, &nD);
    int32_t tomorrowKey = alarm_day_key(nY, nM, nD);
    fixed_alarm_t a{};
    a.enabled = true;
    a.daily = ac.daily;
    a.hour = ac.hour;
    a.minute = ac.minute;
    /* One-shot alarms remember their DAY: "maine la 7" said at 06:00 must not
       ring one hour later, it must ring tomorrow. "o data" without "maine"
       keeps the next-occurrence meaning. */
    a.date_key = ac.daily ? 0
                          : fixed_alarm_pick_date(ac.hour, ac.minute, lt.tm_hour, lt.tm_min,
                                                  dayKey, tomorrowKey, ac.tomorrow);
    /* Arming exactly in the current minute starts from tomorrow. */
    a.last_day = (ac.hour == lt.tm_hour && ac.minute == lt.tm_min) ? dayKey : 0;
    alarmLock();
    alarmStoreLocked(a);
    alarmPersistLocked(a);
    alarmUnlock();
    alarmRingStop();
    char b[80];
    snprintf(b, sizeof(b), "Alarma la %02d:%02d, %s.", (int)ac.hour, (int)ac.minute,
             ac.daily ? "zilnic" : (ac.tomorrow ? "maine" : "o data"));
    outText = b; outMood = "happy";
    postAnim(EV_TIMER_SET);
    return true;
  }

  if (ac.kind == ASSIST_ALARM_CANCEL) {
    alarmLock();
    fixed_alarm_t a = alarmSnapshot();
    bool active = a.enabled || alarmRingActive(now);
    if (!active) {
      /* No fixed alarm: let the existing relative timer branch handle
         "anuleaza alarma" (it also cancels a running countdown). */
      alarmUnlock();
      return false;
    }
    if (a.enabled) {
      a.enabled = false;
      a.last_day = 0;
      alarmStoreLocked(a);
      alarmPersistLocked(a);
    }
    alarmUnlock();
    alarmRingStop();
    outText = "Alarma anulata.";
    outMood = "neutral";
    return true;
  }

  if (ac.kind == ASSIST_ALARM_QUERY) {
    if (alarmRingActive(now)) { outText = "Alarma suna acum."; outMood = "neutral"; return true; }
    fixed_alarm_t a = alarmSnapshot();
    if (!a.enabled) { outText = "Nu am alarma pornita."; outMood = "neutral"; return true; }
    char b[80];
    snprintf(b, sizeof(b), "Alarma e la %02d:%02d, %s.", (int)a.hour, (int)a.minute,
             a.daily ? "zilnic" : "o data");
    outText = b; outMood = "neutral";
    return true;
  }

  if (ac.kind == ASSIST_ALARM_RING_STOP) {
    if (!alarmRingActive(now)) {
      /* No fixed alarm ringing: keep the old relative-timer stop path. */
      return false;
    }
    alarmRingStop();
    outText = "Alarma oprita.";
    outMood = "neutral";
    return true;
  }
  return false;
}

static bool tryInstantLocalCmd(const std::string &heard, std::string &outText, std::string &outMood, bool allowSntpWait) {
  std::string n = norm_text(heard);
  deskbot_cfg_t snapCfg;
  copyCfgSafe(&snapCfg);

  if (alarmHandleCommand(heard, outText, outMood)) return true;
  if (wol_command_request(heard.c_str())) {
    if (!snapCfg.mac[0]) {
      outText = "Nu am MAC-ul setat.";
      outMood = "sad";
    } else if (net_wol(snapCfg.mac)) {
      outText = "Trezesc PC-ul.";
      outMood = "happy";
    } else {
      outText = "MAC invalid sau WiFi.";
      outMood = "sad";
    }
    return true;
  }

  if (n == "ip" || has_words(n, "care e ip") || has_words(n, "care e ipul") || n.find("adresa ip") != std::string::npos ||
      has_words(n, "ce ip") || has_words(n, "ce retea") ||
      n.find("show ip") != std::string::npos || n.find("arata ip") != std::string::npos) {
    char ipbuf[24] = {0};
    net_ip(ipbuf, sizeof(ipbuf));
    outText = std::string("IP: ") + ipbuf + " (" DESKBOT_HOSTNAME ".local)";
    outMood = "happy";
    return true;
  }

  if (n == "ceas" || n == "ora" || n.find("cat e ceasul") != std::string::npos ||
      has_words(n, "ce ora") || n.find("cat este ora") != std::string::npos) {
    int h = 0, m = 0;
    bool ok = net_time(&h, &m, nullptr, nullptr, nullptr);
    if (!ok && allowSntpWait) {
      net_wait_time(2000);
      ok = net_time(&h, &m, nullptr, nullptr, nullptr);
    }
    if (ok) {
      char buf[32];
      snprintf(buf, sizeof(buf), "Este ora %02d:%02d.", h, m);
      outText = buf;
      outMood = "neutral";
      postAnim(EV_TIME, h, m);
    } else {
      outText = "Nu stiu inca ora.";
      outMood = "sad";
    }
    return true;
  }

  return false;
}

// ---- voice timer + animation events from what was heard ----
static void timerPersist(int32_t remainingSec) {
  if (config_begin_batch()) {
    config_set_int_batch("timersec", (int)remainingSec);
    config_commit_batch();
  } else {
    /* a concurrent /save owns the batch: never leave the old "timersec" in NVS
       (it would resurrect a cancelled timer after the next reboot) */
    config_set_int("timersec", (int)remainingSec);
  }
}

static void timerArm(int totalSec) {
  int32_t nowSec = (int32_t)(nowMs() / 1000);
  timerAtSec = nowSec + totalSec;
  timerPersist(totalSec);        // NVS keeps the REMAINING time, refreshed at most once a minute while it runs
}

static void timerCancel(void) {
  timerAtSec = 0;
  timerPersist(0);
}

static bool animTextHook(const std::string &heard, std::string &outText, std::string &outMood) {
  std::string n = norm_text(heard);

  /* Fixed alarm and weather run before the relative timer: "pune alarma la 7:30"
     is a clock alarm, while "alarma 30 secunde" stays a relative timer. Weather
     does a blocking fetch, so it only runs here in the ask worker. */
  {
    assist_cmd_t ac = assist_parse(heard.c_str());
    if (ac.kind == ASSIST_WEATHER) {
      deskbot_cfg_t wxCfg;
      copyCfgSafe(&wxCfg);
      std::string city = wxCfg.wx_city[0] ? wxCfg.wx_city : "Chisinau";
      weather_answer(city.c_str(), ac.temp_only, outText, outMood);
      return true;
    }
    if (alarmHandleCommand(heard, outText, outMood)) return true;
  }

  bool wantTimer = n.find("timer") != std::string::npos || n.find("cronometru") != std::string::npos || n.find("temporizator") != std::string::npos ||
                   has_words(n, "alarma");
  if (wantTimer) {
    /* "cum se opreste alarma?" / "nu opri alarma" are questions/negations, not
       orders; only cancel on a real imperative. */
    bool question = has_words(n, "cum") || has_words(n, "ce") || has_words(n, "cand") ||
                    has_words(n, "pot") || has_words(n, "stii");
    bool negated  = has_words(n, "nu") || has_words(n, "fara");
    if (!question && !negated &&
        (n.find("opreste") != std::string::npos || n.find("anuleaza") != std::string::npos || n.find("sterge") != std::string::npos)) {
      timerCancel();
      outText = "Timer oprit."; outMood = "neutral"; return true;
    }
    {   // "alarma la 7" / "la ora 7" = a clock time; only relative timers are supported.
        // "pune timer la 5 minute" is relative, even though it also starts with "la".
      size_t la = n.find(" la ");
      bool clockTime = n.find(" la ora ") != std::string::npos;
      if (!clockTime && la != std::string::npos && la + 4 < n.size() &&
          n[la + 4] >= '0' && n[la + 4] <= '9') {
        bool hasUnit = n.find(" minut", la) != std::string::npos ||
                       n.find(" secund", la) != std::string::npos ||
                       n.find(" ora", la) != std::string::npos ||
                       n.find(" ore", la) != std::string::npos ||
                       n.find(" ceas", la) != std::string::npos;
        bool explicitTimer = n.find("timer") != std::string::npos ||
                             n.find("cronometru") != std::string::npos ||
                             n.find("temporizator") != std::string::npos;
        clockTime = !hasUnit && !explicitTimer;
      }
      if (clockTime && n.find("peste") == std::string::npos) {
        outText = has_words(n, "alarma") ? "Spune: pune alarma la 7:30."
                                          : "Pot doar timer, ex: peste 10 minute.";
        outMood = "think"; return true;
      }
    }
    bool verb = n.find("pune") != std::string::npos || n.find("seteaza") != std::string::npos || n.find("porneste") != std::string::npos ||
                n.find("fa ") != std::string::npos || n.find("vreau") != std::string::npos;
    int unit = 60, v = 0;
    int total = spoken_duration_sec(n, &unit, &v);
    if (total == 0 && !verb) return false;                   // just talking about timers: normal AI answer
    if (total < 0) { outText = "Maxim 24 de ore."; outMood = "think"; return true; }
    if (total == 0) {
      outText = has_words(n, "alarma") ? "La ce ora sa pun alarma?" : "Cate minute sa pun?";
      outMood = "think"; return true;
    }
    timerArm(total);
    char b[48];
    if (total % 3600 == 0)      snprintf(b, sizeof b, "Timer: %d %s.", total / 3600, total == 3600 ? "ora" : "ore");
    else if (total % 60 == 0)   snprintf(b, sizeof b, "Timer: %d min.", total / 60);
    else                        snprintf(b, sizeof b, "Timer: %d sec.", total);
    (void)unit; (void)v;
    outText = b; outMood = "happy";
    postAnim(EV_TIMER_SET);
    return true;
  }
  if (n.find("cate cereri") != std::string::npos || n.find("cereri azi") != std::string::npos || n.find("cat mai pot") != std::string::npos ||
      n.find("limita api") != std::string::npos || n.find("limita de cereri") != std::string::npos) {
    int grem = ai_groq_remaining_day();
    char b[96];
    if (grem >= 0) snprintf(b, sizeof b, "Azi: %d cereri trimise. Groq mai are %d.", quotaCount.load(), grem);
    else           snprintf(b, sizeof b, "Azi: %d cereri API trimise.", quotaCount.load());
    outText = b; outMood = "neutral";
    return true;
  }
  AnimEvent ev = animEventFromText(n.c_str());
  if (ev == EV_SLEEP && is_sleep_request(n)) {
    postAnim(EV_SLEEP);
    /* The reply's subtitle would otherwise be read on the next frame as "new
       activity" and instantly wake the robot we just put to sleep. */
    noWakeUntilMs.store((uint32_t)(nowMs() + 4000));
    outText = "Noapte buna!"; outMood = "sleepy"; return true;
  }
  if (ev != EV_NONE && ev != EV_TIME && ev != EV_SLEEP) postAnim(ev);     // praise / music / idea / confetti ...: it plays while the normal answer is prepared
  return false;
}

static bool handleLocalCmd(const std::string &heard, std::string &outText, std::string &outMood) {
  /* An open "Sigur? Spune da" owns this sentence: only a clear "da" performs
     the erase, an explicit refusal cancels it, silence times out, and any other
     sentence cancels the question and is then handled normally. */
  if (confirm_pending()) {
    confirm_result_t cr = confirm_take(heard.c_str(), esp_timer_get_time() / 1000);
    if (cr == CONFIRM_YES) {
      outText = "Sterg datele WiFi si repornesc.";
      outMood = "sad";
      ai_erase_wifi_credentials();   /* restarts, never returns */
      return true;
    }
    if (cr == CONFIRM_NO) {
      outText = "Am anulat. Nu am sters nimic.";
      outMood = "neutral";
      return true;
    }
    if (cr == CONFIRM_EXPIRED) {
      outText = "Am anulat: nu ai raspuns.";
      outMood = "neutral";
      return true;
    }
    /* CONFIRM_OTHER: the question is closed; fall through to normal handling */
  }
  if (animTextHook(heard, outText, outMood)) return true;
  if (tryInstantLocalCmd(heard, outText, outMood, false)) {
    return true;
  }
  deskbot_cfg_t snapCfg;
  copyCfgSafe(&snapCfg);

  bool needVision = false;
  vision_mode_t vMode = VISION_SEE;
  char localBuf[192] = {0};
  uint8_t localMood = 0;
  if (ai_dispatch_local(heard.c_str(), localBuf, sizeof(localBuf), &localMood, &needVision, &vMode)) {
    if (!needVision) {
      outText = localBuf;
      outMood = moodNameFromId(localMood);
      return true;
    }
    if (!cam_ok()) { outText = "Nu am camera."; outMood = "sad"; return true; }
    uint8_t *jpg = nullptr; size_t len = 0;
    setStage("CAM_PHOTO");
    visionBusy = true;
    if (!cam_photo(&jpg, &len)) { visionBusy = false; outText = "Poza a esuat."; outMood = "sad"; return true; }
    std::string raw, err;
    setStage("ASK_VISION");
    bool ok = ai_vision(&snapCfg, jpg, len, ai_vision_prompt(vMode), raw, err);
    mem::release(jpg);
    visionBusy = false;
    if (!ok) { outText = err; outMood = "sad"; askFailed = true; }
    else     { parse_mood_reply(raw, outMood, outText); }
    return true;
  }

  std::string n = norm_text(heard);
  bool isVision = n.find("ce e asta") != std::string::npos || n.find("ce este asta") != std::string::npos ||
                  n.find("ce i asta") != std::string::npos || n.find("what is this") != std::string::npos ||
                  n.find("what do you see") != std::string::npos;
  bool isRead   = n.find("read this") != std::string::npos;
  if (isVision || isRead) {
    if (!cam_ok()) { outText = "Nu am camera."; outMood = "sad"; return true; }
    uint8_t *jpg = nullptr; size_t len = 0;
    setStage("CAM_PHOTO");
    visionBusy = true;
    if (!cam_photo(&jpg, &len)) { visionBusy = false; outText = "Poza a esuat."; outMood = "sad"; return true; }
    std::string raw, err;
    setStage("ASK_VISION");
    bool ok = ai_vision(&snapCfg, jpg, len, ai_vision_prompt(isRead ? VISION_READ : VISION_SEE), raw, err);
    mem::release(jpg);
    visionBusy = false;
    if (!ok) { outText = err; outMood = "sad"; askFailed = true; }
    else     { parse_mood_reply(raw, outMood, outText); }
    return true;
  }
  return false;
}

static void setMoodAndText(const std::string &newText, const std::string &newMood) {
  /* Drop a stale low-priority overlay (e.g. the "Ma uit..." posted before a
     failed capture) so it cannot hide the real error/reply. */
  overlay_clear_low();
  /* never touch shownText/mood outside the lock: the UI task reads them while
     rendering, and a concurrent std::string assignment is a data race */
  {
    MutexGuard lock(stateMux);
    shownText = newText;
    mood = newMood;
  }
  behavior_on_mood(moodIdFromName(newMood.c_str()));
}

static void processAskText(const std::string &heard) {
  std::string outText, outMood, err;
  askFailed = false;
  if (heard.empty()) return;
  if (handleLocalCmd(heard, outText, outMood)) {
    setMoodAndText(outText, outMood);
    return;
  }
  deskbot_cfg_t snapCfg;
  copyCfgSafe(&snapCfg);
  std::string raw;
  setStage("ASK_CHAT");
  if (!ai_chat(&snapCfg, heard, raw, err)) {
    askFailed = true;
    setMoodAndText(err, "sad");
  } else {
    parse_mood_reply(raw, outMood, outText);
    setMoodAndText(outText, outMood);
  }
}

/* The only local answer a remote chat may get: the clock (read-only). */
static bool remoteReadOnlyAnswer(const std::string &heard, std::string &outText, std::string &outMood) {
  if (remote::localChatKind(heard.c_str()) != remote::LocalKind::Time) return false;
  int h = 0, m = 0;
  if (net_time(&h, &m, nullptr, nullptr, nullptr)) {
    char buf[32];
    snprintf(buf, sizeof(buf), "Este ora %02d:%02d.", h, m);
    outText = buf;
    outMood = "neutral";
  } else {
    outText = "Nu stiu inca ora.";
    outMood = "sad";
  }
  return true;
}

/* Remote chat goes ONLY to the AI (plus the clock shortcut). It deliberately
   does not call handleLocalCmd(): no "sterge wifi"/confirm erase, no camera or
   vision ("ce vezi"), no reboot ("restart"), no alarm/timer, no WoL, no sleep,
   no settings, no animations triggered by text. */
static void processAskRemoteText(const std::string &heard) {
  std::string outText, outMood, err;
  askFailed = false;
  if (heard.empty()) return;
  if (remoteReadOnlyAnswer(heard, outText, outMood)) {
    setMoodAndText(outText, outMood);
    return;
  }
  deskbot_cfg_t snapCfg;
  copyCfgSafe(&snapCfg);
  std::string raw;
  setStage("ASK_CHAT");
  if (!ai_chat(&snapCfg, heard, raw, err)) {
    askFailed = true;
    setMoodAndText(err, "sad");
  } else {
    parse_mood_reply(raw, outMood, outText);
    setMoodAndText(outText, outMood);
  }
}

static void webGetStatus(deskbot_web_status_t *out) {
  if (!out) return;
  memset(out, 0, sizeof(*out));
  net_ip(out->ip, sizeof(out->ip));
  snprintf(out->mdns, sizeof(out->mdns), "%s.local", DESKBOT_HOSTNAME);
  deskbot_cfg_t c = {};
  {
    MutexGuard lock(stateMux);
    if (lock.locked()) {
      c = cfg;   /* one coherent snapshot: webSetModel mutates cfg under this lock */
      snprintf(out->ssid, sizeof(out->ssid), "%s", c.ssid);
      snprintf(out->mood, sizeof(out->mood), "%s", activeFace.c_str());
      snprintf(out->subtitle, sizeof(out->subtitle), "%s", shownText.c_str());
      snprintf(out->ai_provider, sizeof(out->ai_provider), "%s", c.ai_provider[0] ? c.ai_provider : "auto");
      snprintf(out->ai_model, sizeof(out->ai_model), "%s", c.ai_model);
      snprintf(out->vis_model, sizeof(out->vis_model), "%s", c.vis_model);
    }
  }
  out->rssi = net_rssi();
  out->wake_mode = c.wake;
  out->cam_ok = gCamReady;
  out->mic_ok = gMicReady;
  out->listening = micListening;
  out->busy = askBusy;
  deskbot_presence_t pr = cam_presence();
  out->away = pr.away;
  out->moving = pr.moving;
  out->pres_ok = pr.ok;
  out->pres_diff = pr.diff;
  out->pres_frames = (unsigned int)pr.frames;
  out->pres_x = pr.x;
  out->pres_y = pr.y;
  out->cam_mode = pr.mode;
  out->cam_sleeping = pr.sleeping;
  out->mic_level = (int)audio_last_level();
  out->fps = fpsNow;
  out->frames_skipped = framesSkipped;
  out->brightness = display_contrast();
  out->timer_left_s = timerLeftS;
  out->stack_ui = hUi ? (uint32_t)uxTaskGetStackHighWaterMark(hUi) : 0u;
  out->stack_mic = hMic ? (uint32_t)uxTaskGetStackHighWaterMark(hMic) : 0u;
  out->stack_ask = hAsk ? (uint32_t)uxTaskGetStackHighWaterMark(hAsk) : 0u;
  {
    TaskHandle_t hc = (TaskHandle_t)cam_task_handle();
    TaskHandle_t ht = (TaskHandle_t)thermal_task_handle();
    out->stack_cam = hc ? (uint32_t)uxTaskGetStackHighWaterMark(hc) : 0u;
    out->stack_thermal = ht ? (uint32_t)uxTaskGetStackHighWaterMark(ht) : 0u;
  }
  out->free_heap = (unsigned int)heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
  out->total_heap = (unsigned int)heap_caps_get_total_size(MALLOC_CAP_INTERNAL);
  out->min_heap = (unsigned int)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL);
  out->largest_heap = (unsigned int)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL);
  out->free_psram = (unsigned int)heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
  out->total_psram = (unsigned int)heap_caps_get_total_size(MALLOC_CAP_SPIRAM);
  out->min_psram = (unsigned int)heap_caps_get_minimum_free_size(MALLOC_CAP_SPIRAM);
  out->largest_psram = (unsigned int)heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM);
  out->uptime_s = (unsigned int)(nowMs() / 1000);
  out->reset_reason = (int)esp_reset_reason();
  snprintf(out->last_stage, sizeof(out->last_stage), "%s", lastCrashStage);
  out->sh1106 = (c.sh1106 != 0);
  out->mirror = (c.mirror != 0);
  out->sub_on = subOn;
  out->ask_worker_ok = askWorkerReady;
  out->has_groq = (c.groq_key[0] != '\0');
  out->has_gemini = (c.gemini_key[0] != '\0');
  out->has_mac = (c.mac[0] != '\0');
}

static std::atomic<int> brightReq{-1}; /* panel slider: 0..100 %, -1 = keep */

static void webSetBrightness(int pct) {
  if (pct < 0) pct = 0;
  if (pct > 100) pct = 100;
  brightReq = pct;
  webActivity = true;
}

static void webGetTelemetry(telemetry_t *out) {
  if (!out) return;
  memset(out, 0, sizeof(*out));
  out->uptime_s       = (uint32_t)(nowMs() / 1000);
  out->dram_free      = (uint32_t)heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
  out->dram_largest   = (uint32_t)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL);
  out->dram_min       = (uint32_t)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL);
  out->psram_free     = (uint32_t)heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
  out->psram_largest  = (uint32_t)heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM);
  out->psram_total    = (uint32_t)heap_caps_get_total_size(MALLOC_CAP_SPIRAM);
  out->rssi           = net_rssi();
  out->thermal_state  = (int)thermal_state();
  out->soc_c          = thermal_soc_celsius();
  out->has_soc        = thermal_sensor_ok();
  out->fps            = fpsNow;
  out->frames         = framesTotal;
  out->frames_skipped = framesSkipped;
  out->stack_ui       = hUi ? (uint32_t)uxTaskGetStackHighWaterMark(hUi) : 0u;
  out->stack_mic      = hMic ? (uint32_t)uxTaskGetStackHighWaterMark(hMic) : 0u;
  out->stack_ask      = hAsk ? (uint32_t)uxTaskGetStackHighWaterMark(hAsk) : 0u;
  {
    TaskHandle_t hc = (TaskHandle_t)cam_task_handle();
    TaskHandle_t ht = (TaskHandle_t)thermal_task_handle();
    out->stack_cam = hc ? (uint32_t)uxTaskGetStackHighWaterMark(hc) : 0u;
    out->stack_thermal = ht ? (uint32_t)uxTaskGetStackHighWaterMark(ht) : 0u;
  }
  out->cam_mode     = (uint8_t)cam_get_mode();
  out->behavior     = (uint8_t)behavior_state();
  out->timer_left_s = timerLeftS;
  out->brightness   = display_contrast();
  {
    uint32_t f = 0, pg = 0;
    display_stats(&f, &pg);
    out->oled_pages = pg;
  }
}

static void webSetMood(const char *m) {
  if (!m || !stateMux) return;
  webActivity = true;
  {
    MutexGuard lock(stateMux);
    webMoodReq = m;
  }
}

static void webSetSubtitle(const char *text, const char *m) {
  if (!stateMux) return;
  webActivity = true;
  {
    MutexGuard lock(stateMux);
    webSubReq = text ? text : "";
    webSubMood = (m && m[0]) ? m : "happy";
  }
}

static void webTriggerWake(void) { webWakeReq = true; webActivity = true; }
static void webTriggerShowIp(void) { webShowIpReq = true; webActivity = true; }
static void webPlayAnim(int id) { webAnimReq = id; webActivity = true; }

static bool webQueueChat(const char *message) {
  if (!message || !message[0] || !stateMux) return false;
  MutexGuard lock(stateMux);
  if (!lock.locked()) return false;
  /* Never overwrite a message that is still waiting for the worker, and never
     claim a free queue slot while an AI or voice request is still running. */
  bool freeSlot = !askBusy && !utterReady && webChatReq.empty();
  if (freeSlot) { webChatReq = message; webActivity = true; }
  return freeSlot;
}

static void webGetCfg(deskbot_cfg_t *out) { copyCfgSafe(out); }

static void webSetModel(const char *provider, const char *model, const char *visModel) {
  std::string pv = (provider && provider[0]) ? provider : "auto";
  if (pv != "groq" && pv != "gemini") pv = "auto";
  std::string md = (model && strcmp(model, "auto") != 0) ? model : "";
  std::string vm = (visModel && strcmp(visModel, "auto") != 0) ? visModel : "";
  if (md.size() > sizeof(cfg.ai_model) - 1) md.resize(sizeof(cfg.ai_model) - 1);
  if (vm.size() > sizeof(cfg.vis_model) - 1) vm.resize(sizeof(cfg.vis_model) - 1);
  {
    MutexGuard lock(stateMux);
    snprintf(cfg.ai_provider, sizeof(cfg.ai_provider), "%s", pv.c_str());
    snprintf(cfg.ai_model, sizeof(cfg.ai_model), "%s", md.c_str());
    snprintf(cfg.vis_model, sizeof(cfg.vis_model), "%s", vm.c_str());
  }
  bool saved = config_set_str("aiprov", pv.c_str());
  saved = config_set_str("aimodel", md.c_str()) && saved;
  saved = config_set_str("vismodel", vm.c_str()) && saved;
  if (!saved) ESP_LOGW(TAG, "model settings changed in RAM but NVS write failed");
}

static void webSetCamMode(int mode) {
  if (mode < 0 || mode > 2) mode = 0;
  {
    MutexGuard lock(stateMux);
    cfg.cam_mode = mode;
  }
  config_set_int("cammode", mode);
  cam_set_mode(mode);
}

static void webSetEyes(const deskbot_eyes_cfg_t *ec) {
  if (!ec) return;
  webActivity = true;
  {
    MutexGuard lock(stateMux);
    webEyesReq = *ec;
    webEyesDirty = true;
  }
}

static bool webExecLocal(const char *message, char *outText, size_t outCap, char *outMood, size_t moodCap) {
  if (!message || !message[0]) return false;
  std::string txt, md;
  if (!tryInstantLocalCmd(message, txt, md, false)) return false;
  if (outText && outCap > 0) snprintf(outText, outCap, "%s", txt.c_str());
  if (outMood && moodCap > 0) snprintf(outMood, moodCap, "%s", md.c_str());
  webSetSubtitle(txt.c_str(), md.c_str());
  ESP_LOGI(TAG, "Comanda locala: '%s' -> [%s] %s", message, md.c_str(), txt.c_str());
  return true;
}

static void remoteApplyAlarm(const remote::Command &c) {
  int64_t now = nowMs();
  if (c.kind == remote::CmdKind::AlarmOff) {
    alarmLock();
    fixed_alarm_t a = alarmSnapshot();
    bool active = a.enabled || alarmRingActive(now);
    if (a.enabled) {
      a.enabled = false;
      a.last_day = 0;
      alarmStoreLocked(a);
      alarmPersistLocked(a);
    }
    alarmUnlock();
    if (alarmRingActive(now)) alarmRingStop();
    const char *txt = active ? "Alarma oprita." : "Nu am alarma pornita.";
    webSetSubtitle(txt, "neutral");
    remote_send_reply(c.id, true, txt, "neutral", nullptr);
    return;
  }
  time_t tt = time(nullptr);
  struct tm lt;
  if (tt < 1700000000 || localtime_r(&tt, &lt) == nullptr) {
    remote_send_reply(c.id, false, nullptr, nullptr, "clock");
    return;
  }
  int32_t dayKey = alarm_day_key(lt.tm_year + 1900, lt.tm_mon + 1, lt.tm_mday);
  int nY = 0, nM = 0, nD = 0;
  alarm_next_date(lt.tm_year + 1900, lt.tm_mon + 1, lt.tm_mday, &nY, &nM, &nD);
  int32_t tomorrowKey = alarm_day_key(nY, nM, nD);
  fixed_alarm_t a{};
  a.enabled = true;
  a.daily = c.daily;
  a.hour = (uint8_t)c.hour;
  a.minute = (uint8_t)c.minute;
  a.date_key = c.daily ? 0 : fixed_alarm_pick_date(c.hour, c.minute, lt.tm_hour, lt.tm_min, dayKey, tomorrowKey, false);
  a.last_day = (c.hour == lt.tm_hour && c.minute == lt.tm_min) ? dayKey : 0;
  alarmLock();
  alarmStoreLocked(a);
  alarmPersistLocked(a);
  alarmUnlock();
  alarmRingStop();
  char txt[80];
  snprintf(txt, sizeof(txt), "Alarma la %02d:%02d, %s.", c.hour, c.minute, c.daily ? "zilnic" : "o data");
  postAnim(EV_TIMER_SET);
  webSetSubtitle(txt, "happy");
  remote_send_reply(c.id, true, txt, "happy", nullptr);
}

/* Applies one validated command from the MQTT task in the UI loop (the only
   task that touches the display, mood, alarm and the AI queue). */
static void remoteApplyCommand(const remote::Command &c) {
  switch (c.kind) {
    case remote::CmdKind::Say:
      webSetSubtitle(c.text, c.mood);
      remote_send_reply(c.id, true, nullptr, nullptr, nullptr);
      return;
    case remote::CmdKind::Mood:
      webSetMood(c.mood);
      remote_send_reply(c.id, true, nullptr, nullptr, nullptr);
      return;
    case remote::CmdKind::Anim:
      webPlayAnim(c.anim);
      remote_send_reply(c.id, true, nullptr, nullptr, nullptr);
      return;
    case remote::CmdKind::AlarmSet:
    case remote::CmdKind::AlarmOff:
      remoteApplyAlarm(c);
      return;
    case remote::CmdKind::Chat: {
      std::string txt(c.text);
      std::string answer, md;
      if (remoteReadOnlyAnswer(txt, answer, md)) {
        webSetSubtitle(answer.c_str(), md.c_str());
        remote_send_reply(c.id, true, answer.c_str(), md.c_str(), nullptr);
        return;
      }
      if (askBusy || utterReady || !askWorkerReady || !askSem) {
        remote_send_reply(c.id, false, nullptr, nullptr, "busy");
        return;
      }
      bool ok = false;
      {
        MutexGuard lock(stateMux);
        if (lock.locked()) {
          ok = webChatReq.empty();
          if (ok) {
            askTextReq = txt;
            askRemoteOnly = true;
          }
        }
      }
      if (!ok) {
        remote_send_reply(c.id, false, nullptr, nullptr, "busy");
        return;
      }
      remoteChatId = c.id;
      remoteChatActive = true;
      askIsVoice = false;
      askBusy = true;
      askDone = false;
      remote_ai_begin();
      cam_pause_presence(true);
      xSemaphoreGive(askSem);
      return;
    }
    default:
      return;
  }
}

static void processAskVoice(int n) {
  std::string heard, outText, outMood, err;
  askFailed = false;
  deskbot_cfg_t snapCfg;
  copyCfgSafe(&snapCfg);

  setStage("ASK_STT");
  if (!ai_stt(&snapCfg, pcm, n, heard, err)) {
    askFailed = true;
    setMoodAndText(err, "sad");
    return;
  }
  ESP_LOGI(TAG, "Auzit: %s", heard.c_str());

  std::string low = norm_text(heard);
  if (low.size() < 2) {
    /* STT returned no words: tell the user instead of silently blanking the
       face (a real logical command like "vizionare" is handled below). While a
       "Spune da" question is open, keep it visible: an empty transcript is not
       an answer and must not look like the robot ignored one. */
    if (confirm_pending()) return;
    setMoodAndText("Nu am inteles.", "think");
    return;
  }
  if (low.find("vizionare") != std::string::npos || low.find("subtitr") != std::string::npos) {
    setMoodAndText("", "neutral");
    return;
  }

  if (handleLocalCmd(heard, outText, outMood)) {
    setMoodAndText(outText, outMood);
    return;
  }

  std::string raw;
  setStage("ASK_CHAT");
  if (!ai_chat(&snapCfg, heard, raw, err)) {
    askFailed = true;
    setMoodAndText(err, "sad");
  } else {
    parse_mood_reply(raw, outMood, outText);
    setMoodAndText(outText, outMood);
  }
}

static void askWorker(void *) {
  for (;;) {
    if (xSemaphoreTake(askSem, portMAX_DELAY) != pdTRUE) continue;
    /* Model autodetection reuses this 16 KB TLS-capable stack instead of
       creating a second transient task at boot (internal RAM is tight). */
    if (modelDetectReq.exchange(false, std::memory_order_acq_rel)) {
      setStage("AI_MODELS");
      modelDetectBusy.store(true, std::memory_order_release);
      try {
        deskbot_cfg_t c;
        copyCfgSafe(&c);
        remote_ai_begin();
        ai_autodetect(&c);
      } catch (const std::bad_alloc &) {
        ESP_LOGE(TAG, "AI model detection: insufficient memory");
      } catch (...) {
        ESP_LOGE(TAG, "AI model detection failed");
      }
      modelDetectBusy.store(false, std::memory_order_release);
      setStage("IDLE");
      continue;
    }
    behavior_on_ai_start();
    try {
      if (askIsVoice) {
        int n = askVoiceSamples;
        processAskVoice(n);
      } else {
        std::string msg;
        if (stateMux) {
          MutexGuard lock(stateMux);
          msg.swap(askTextReq);
        }
        if (askRemoteOnly.exchange(false, std::memory_order_acq_rel)) processAskRemoteText(msg);
        else processAskText(msg);
      }
    } catch (const std::bad_alloc &) {
      askFailed = true;
      setMoodAndText("Memorie insuficienta", "sad");
    } catch (...) {
      askFailed = true;
      setMoodAndText("Eroare AI", "sad");
    }
    behavior_on_ai_done();
    setStage("IDLE");
    cam_pause_presence(false);
    std::atomic_thread_fence(std::memory_order_seq_cst);
    askDone = true;
  }
}

static void ota_verify_task(void *arg) {
  (void)arg;
  const int64_t deadline_ms = 240000;   /* WiFi retry with backoff can take ~90 s at boot */
  int64_t start = esp_timer_get_time() / 1000;
  deskbot_cfg_t c;
  copyCfgSafe(&c);
  const bool hasWifi = config_has_wifi(&c);

  while (true) {
    vTaskDelay(pdMS_TO_TICKS(2000));
    int64_t elapsed = esp_timer_get_time() / 1000 - start;

    if (!hasWifi) {
      ota_mark_healthy();
      ESP_LOGI("ota", "AP-only boot verified healthy (stiva min libera: %lu B)", (unsigned long)uxTaskGetStackHighWaterMark(NULL));
      vTaskDelete(NULL);
      return;
    }
    if (net_connected()) {
      ota_mark_healthy();
      ESP_LOGI("ota", "verified healthy after %lld ms (stiva min libera: %lu B)", (long long)elapsed, (unsigned long)uxTaskGetStackHighWaterMark(NULL));
      vTaskDelete(NULL);
      return;
    }
    if (elapsed >= deadline_ms) {
      ESP_LOGE("ota", "WiFi down after %lld ms — rolling back", (long long)elapsed);
      vTaskDelay(pdMS_TO_TICKS(1000));
      /* Mark the pending image invalid so the bootloader returns to the old
         slot; a plain restart can boot the same unverified app again. */
      if (esp_ota_mark_app_invalid_rollback_and_reboot() != ESP_OK) esp_restart();
    }
  }
}

// shows a local (offline) answer exactly like the web "show IP" does: subtitle + mood, no API call
static void showLocalReply(const std::string &txt, const char *md, int64_t now) {
  overlay_clear_low();
  {
    MutexGuard lock(stateMux);
    if (lock.locked()) {
      shownText = txt;
      mood = md;
    }
  }
  manualMoodUntil = now + 6000;
  behavior_on_mood(moodIdFromName(md));
  setSubtitle(txt);
}

/* Log a task's stack high-water mark only when it reaches a NEW minimum (or drops
   under 1 KB). Safe to call after 60 s of boot and after every AI round-trip, so
   late TLS/vision peaks are measured too instead of missing the one-shot 60 s probe. */
static void auditStackWatermarks(void) {
  static uint32_t minSeen[5] = {0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu};
  struct { const char *name; TaskHandle_t h; } tasks[5] = {
    {"ui", hUi}, {"mic", hMic}, {"ask", hAsk},
    {"cam", (TaskHandle_t)cam_task_handle()},
    {"soc", (TaskHandle_t)thermal_task_handle()},
  };
  for (int i = 0; i < 5; i++) {
    if (!tasks[i].h) continue;
    uint32_t wm = (uint32_t)uxTaskGetStackHighWaterMark(tasks[i].h);
    if (wm >= minSeen[i]) continue;
    minSeen[i] = wm;
    if (wm < 1024)
      ESP_LOGW(TAG, "stiva '%s': %lu B liberi la varf (minim nou) - risc de stack overflow", tasks[i].name, (unsigned long)wm);
    else
      ESP_LOGI(TAG, "stiva '%s': %lu B liberi la varf (minim nou)", tasks[i].name, (unsigned long)wm);
  }
}

static void modelDetectTask(void *) {
  modelDetectBusy.store(true, std::memory_order_release);
  try {
    deskbot_cfg_t c;
    copyCfgSafe(&c);
    remote_ai_begin();
    ai_autodetect(&c);
  } catch (const std::bad_alloc &) {
    ESP_LOGE(TAG, "AI model detection: insufficient memory");
  } catch (...) {
    ESP_LOGE(TAG, "AI model detection failed");
  }
  modelDetectBusy.store(false, std::memory_order_release);
  vTaskDelete(nullptr);
}

extern "C" void app_main(void) {
  esp_reset_reason_t rr = esp_reset_reason();
  (void)rr; /* folosit în ESP_LOGW (stub-urile îl lasă neviu) */
  if (rtcStageMagic == RTC_STAGE_MAGIC && rtcStage[0] >= 32 && rtcStage[0] < 127) {
    strncpy(lastCrashStage, rtcStage, sizeof(lastCrashStage) - 1);
    lastCrashStage[sizeof(lastCrashStage) - 1] = '\0';
  }
  setStage("BOOT");
  ESP_LOGW(TAG, "Reset reason=%d | ultima etapa=%s", (int)rr, lastCrashStage[0] ? lastCrashStage : "-");
  esp_err_t ret = nvs_flash_init();
  if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
    ESP_LOGW(TAG, "NVS needs a format (%s)", esp_err_to_name(ret));
    /* Never ESP_ERROR_CHECK here: a failed erase must not reboot the robot
       (it only means the settings will not persist this boot). */
    esp_err_t er = nvs_flash_erase();
    if (er != ESP_OK) ESP_LOGE(TAG, "nvs_flash_erase: %s", esp_err_to_name(er));
    else ret = nvs_flash_init();
  }
  if (ret != ESP_OK) ESP_LOGE(TAG, "nvs_flash_init: %s (settings will not persist)", esp_err_to_name(ret));

  thermal_init();
  overlay_init();
  confirm_init();
  behavior_init();
  ota_init();

  gpio_reset_pin(BOOT_GPIO);
  gpio_set_direction(BOOT_GPIO, GPIO_MODE_INPUT);
  gpio_set_pull_mode(BOOT_GPIO, GPIO_PULLUP_ONLY);

  ai_mem_init();                     /* JSON trees -> PSRAM                     */
  power_init(&s_power, nowMs());
  hUi = xTaskGetCurrentTaskHandle();

  stateMux = xSemaphoreCreateMutex();
  alarmMux = xSemaphoreCreateMutex();
  /* Counting, not binary: the boot-time model detection and a user request
     can be queued back-to-back without one give being lost. */
  askSem = xSemaphoreCreateCounting(4, 0);
  if (askSem) {
    if (xTaskCreate(askWorker, "ask", 16384, nullptr, 1, &hAsk) == pdPASS ||
        xTaskCreate(askWorker, "ask", 12288, nullptr, 1, &hAsk) == pdPASS) {
      askWorkerReady = true;
    } else {
      ESP_LOGE(TAG, "Nu pot porni askWorker!");
    }
  }
  ESP_LOGI(TAG, "PSRAM: %u bytes | internal free: %u bytes | askWorker=%d",
           (unsigned)esp_psram_get_size(),
           (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
           askWorkerReady ? 1 : 0);
  config_load(&cfg);
  {
    nvs_handle_t nh; int32_t qc = 0, qd = -1, ts = 0, br = -1;
    int32_t aon = 0, ahr = 0, amin = 0, adaily = 1, alast = 0, adate = 0;
    if (nvs_open("deskbot", NVS_READONLY, &nh) == ESP_OK) {
      nvs_get_i32(nh, "qcnt", &qc);
      nvs_get_i32(nh, "qday", &qd);
      nvs_get_i32(nh, "timersec", &ts);
      nvs_get_i32(nh, "bright", &br);
      nvs_get_i32(nh, "alarm_on", &aon);
      nvs_get_i32(nh, "alarm_hr", &ahr);
      nvs_get_i32(nh, "alarm_min", &amin);
      nvs_get_i32(nh, "alarm_daily", &adaily);
      nvs_get_i32(nh, "alarm_last", &alast);
      nvs_get_i32(nh, "alarm_date", &adate);
      nvs_close(nh);
    }
    fixed_alarm_t alarmCfg = fixed_alarm_from_nvs(aon, ahr, amin, adaily, alast, adate);
    if (alarmCfg.enabled) {
      ESP_LOGI(TAG, "Alarma reluata: %02d:%02d %s", (int)alarmCfg.hour, (int)alarmCfg.minute,
               alarmCfg.daily ? "zilnic" : "o data");
    } else if (aon != 0) {
      ESP_LOGW(TAG, "Alarma din NVS invalida - oprita");
    }
    alarmStoreLocked(alarmCfg);
    if (qc < 0 || qc > 1000000) qc = 0;
    if (qd < -1 || qd > 100000) qd = -1;
    quotaCount = qc; quotaDay = qd;
    if (br >= 0 && br <= 100)
      power_set_ceiling(&s_power, 0.08f + (float)br / 100.0f * 0.92f);
    /* "timersec" holds the REMAINING seconds: an absolute uptime stamp would
       look already expired after a reboot and ring immediately */
    if (ts > 0 && ts <= 24 * 3600) {
      timerAtSec = (int32_t)(nowMs() / 1000) + ts;
      ESP_LOGI(TAG, "Timer reluat: %ld s ramase", (long)ts);
    } else {
      timerAtSec = 0;
      if (ts != 0) timerPersist(0);
    }
  }
  config_drive_pins(&cfg);
  vTaskDelay(pdMS_TO_TICKS(50));

  /* Start the verifier only after cfg is loaded: it decides from
     config_has_wifi() whether an AP-only boot is acceptable. */
  if (ota_pending_verify()) {
    if (xTaskCreate(ota_verify_task, "ota_v", 6144, NULL, 3, NULL) != pdPASS &&
        xTaskCreate(ota_verify_task, "ota_v", 5120, NULL, 3, NULL) != pdPASS)
      ESP_LOGW(TAG, "nu pot porni task-ul de verificare OTA");
  }

  display_init(cfg.sda, cfg.scl, cfg.sh1106 != 0);
  showStatus("Deskbot ESP-IDF", "BOOT 3s = setup");
  vTaskDelay(pdMS_TO_TICKS(1500));
  if (bootHeld(3000)) runPortal("Setup (BOOT)");

  /* up to ~12 s of 16 kHz audio: PSRAM first, internal RAM only as fallback */
  pcm = (int16_t *)mem::alloc((size_t)maxSamples * sizeof(int16_t));
  if (!pcm) {
    maxSamples = RATE * 2;
    pcm = (int16_t *)mem::alloc((size_t)maxSamples * sizeof(int16_t));
  }

  bool camReady = deskbot_cam_init(cfg.cam_pins);
  gCamReady = camReady;
  if (camReady) {
    int32_t vf = cfg.mirror ? 1 : 0;
    int32_t hm = cfg.mirror ? 1 : 0;
    nvs_handle_t nh;
    if (nvs_open("deskbot", NVS_READONLY, &nh) == ESP_OK) {
      nvs_get_i32(nh, "cam_vf", &vf);
      nvs_get_i32(nh, "cam_hm", &hm);
      nvs_close(nh);
    }
    cam_set_flip(vf != 0, hm != 0);
    cam_set_mode(cfg.cam_mode);
  } else {
    showStatus("Camera oprita", "(merge si fara)");
  }

  bool micReady = audio_init(cfg.sck, cfg.ws, cfg.sd);
  gMicReady = micReady;
  if (!micReady) showStatus("Eroare microfon", "verifica pinii");

  if (micReady && cfg.wake == 0) {
    if (!wake_init()) {
      cfg.wake = 1;
      showStatus("Hi ESP indisponibil", "Folosesc buton BOOT");
      vTaskDelay(pdMS_TO_TICKS(1500));
    }
  }

  if (!config_has_wifi(&cfg)) runPortal("Nu e WiFi setat");
  bool bootAnimOk = false;
  if (display_ok()) {
    /* trigger before the renderer task exists: anim is not thread-safe */
    anim.trigger(EV_WIFI_CONNECTING);
    bootAnimRun = true; bootAnimDone = false;
    if (xTaskCreate(bootAnimTask, "banim", 6144, nullptr, 1, nullptr) == pdPASS) bootAnimOk = true;
    else { bootAnimRun = false; bootAnimDone = true; }
  }
  if (!bootAnimOk) showStatus("Conectare WiFi...", cfg.ssid);

  char why[128] = {0};
  bool wifiOk = false;
  if (config_has_wifi(&cfg)) {
    /* a router that boots slower than the robot must not send us to the AP portal
       on the first miss: 3 attempts with growing timeouts and a short backoff */
    static const int tryTimeoutMs[] = {15000, 20000, 25000};
    const int tries = (int)(sizeof(tryTimeoutMs) / sizeof(tryTimeoutMs[0]));
    for (int i = 0; i < tries && !wifiOk; i++) {
      if (i > 0) {
        ESP_LOGW(TAG, "WiFi retry %d/%d after %d s (%s)", i + 1, tries, 4 * i, why[0] ? why : "?");
        /* the boot animation and showStatus share gfx/display: never run both */
        if (bootAnimOk) {
          bootAnimRun = false;
          while (!bootAnimDone) vTaskDelay(pdMS_TO_TICKS(10));
          bootAnimOk = false;
        }
        if (display_ok()) showStatus("Reincerc WiFi...", cfg.ssid, why[0] ? why : "");
        vTaskDelay(pdMS_TO_TICKS(4000 * i));
      }
      setStage("WIFI_CONNECT");
      wifiOk = net_connect(cfg.ssid, cfg.pass, tryTimeoutMs[i], why, sizeof(why));
    }
  }
  if (bootAnimOk) {
    /* Quiesce the renderer before touching `anim`; on success a fresh renderer
       plays the short "connected" animation. */
    bootAnimRun = false;
    while (!bootAnimDone) vTaskDelay(pdMS_TO_TICKS(10));
    bootAnimOk = false;
    if (wifiOk) {
      anim.trigger(EV_WIFI_OK);
      bootAnimRun = true; bootAnimDone = false;
      if (xTaskCreate(bootAnimTask, "banim", 6144, nullptr, 1, nullptr) == pdPASS) {
        const int64_t t0 = nowMs();
        while (!bootAnimDone && nowMs() - t0 < 2200) vTaskDelay(pdMS_TO_TICKS(20));
        bootAnimRun = false;
        while (!bootAnimDone) vTaskDelay(pdMS_TO_TICKS(10));
      } else {
        bootAnimDone = true;
      }
    } else {
      anim.stop();
    }
  } else {
    /* the boot renderer was stopped on a WiFi retry (or never started): the
       animation object must still leave its looping "connecting" state */
    if (wifiOk) anim.trigger(EV_WIFI_OK);
    else anim.stop();
  }
  if (!wifiOk) {
    showStatus("WiFi nu merge", why);
    vTaskDelay(pdMS_TO_TICKS(2500));
    runPortal(why);
  }

  net_start_sntp();
  net_start_mdns(DESKBOT_HOSTNAME);

  /* Keep a contiguous internal block through the boot allocations and release
     it afterwards. Without it, the persistent task stacks fragment the heap
     into 8 KB pieces and a later TLS handshake has no room for its internal
     structures. Allocated only when the ask worker can own the model probe. */
  void *tlsBallast = nullptr;
  if (askWorkerReady && askSem) {
    tlsBallast = heap_caps_malloc(20 * 1024, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (tlsBallast) ESP_LOGI(TAG, "heap ballast: 20 KB rezervat pentru boot");
    else ESP_LOGW(TAG, "heap ballast: nu am 20 KB liberi la boot");
  }
  deskbot_web_hooks_t webHooks = {
    webGetStatus,
    webSetMood,
    webSetSubtitle,
    webTriggerWake,
    webTriggerShowIp,
    webQueueChat,
    webGetCfg,
    webSetModel,
    webSetCamMode,
    webSetEyes,
    webExecLocal,
    webGetTelemetry,
    webSetBrightness,
    webPlayAnim,
  };
  webserver_start(&webHooks);
  remote_init();
  char ipbuf[24] = {0};
  net_ip(ipbuf, sizeof(ipbuf));
  showStatus("Web server activ!", ipbuf, "http://" DESKBOT_HOSTNAME ".local");
  vTaskDelay(pdMS_TO_TICKS(2200));

  if (micReady) {
    int16_t tmp[320];
    for (int i = 0; i < 20; i++) {
      float l = audio_read(tmp, 320);
      if (l >= 0) noiseFloor += (l - noiseFloor) * 0.1f;
    }
    if (xTaskCreatePinnedToCore(micTask, "mic", 12288, nullptr, 1, &hMic, 1) != pdPASS &&
        xTaskCreatePinnedToCore(micTask, "mic", 10240, nullptr, 1, &hMic, 1) != pdPASS) {
      ESP_LOGE(TAG, "Nu pot porni task-ul microfonului");
      gMicReady = false;
    }
  }
  if (tlsBallast) {
    heap_caps_free(tlsBallast);
    tlsBallast = nullptr;
    ESP_LOGI(TAG, "heap intern dupa boot: free=%u largest=%u",
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL));
  }
  /* Only now: the model probe does a TLS handshake and needs the ballast memory back. */
  if (askWorkerReady && askSem) {
    modelDetectReq.store(true, std::memory_order_release);
    xSemaphoreGive(askSem);
  } else {
    xTaskCreate(modelDetectTask, "modeldet", 16384, nullptr, 1, nullptr);   // TLS + JSON model listing
  }
  if (camReady) cam_start_presence(cfg.mirror != 0);

  int64_t nextFrame = nowMs();
  int errStreak = 0;
  int64_t askSince = 0, awayAt = 0, netDownSince = 0;
  bool boredDone = false, netLostShown = false;
  bool btnDown = false;
  bool alarmStopBtn = false;
  bool alarmRingWasActive = false;
  int64_t lastAlarmClockCheck = 0;
  int64_t btnT0 = 0, btnLastUp = 0;
  int btnClicks = 0;
  int64_t lastSilentWake = 0;
  int silentSeq = 0;

  for (;;) {
    try {
    int64_t now = nowMs();

    /* Remote control: lifecycle/backoff + apply one validated MQTT command.
       MQTT is stopped automatically when RAM is needed by an AI request. */
    remote_tick((uint32_t)now, askBusy.load() || modelDetectBusy.load(), net_connected(),
                net_time(nullptr, nullptr, nullptr, nullptr, nullptr));
    {
      remote::Command rc;
      while (remote_poll_command(&rc)) remoteApplyCommand(rc);
    }

    bool dn = (gpio_get_level(BOOT_GPIO) == 0);
    if (dn && !btnDown) {
      btnDown = true; btnT0 = now;
      if (alarmRingActive(now)) {          /* BOOT opreste alarma imediat */
        alarmRingStop();
        alarmStopBtn = true;
        btnClicks = 0;
        setSubtitle("Alarma oprita.");
        ESP_LOGI(TAG, "Alarma oprita cu BOOT");
      }
    }
    if (dn && btnDown && !alarmStopBtn && now - btnT0 > 3000) runPortal("Setup (BOOT)");
    // "Hi ESP" + silence = offline shortcut (no API): 1st -> time, 2nd -> IP, 3rd -> time, cyclical
    if (silentWakeReq.exchange(false)) {
      if (now - lastSilentWake > 30000) silentSeq = 0;
      lastSilentWake = now;
      std::string t, md;
      if (silentSeq == 0)       tryInstantLocalCmd("ce ora e", t, md, false);
      else if (silentSeq == 1)  tryInstantLocalCmd("arata ip", t, md, false);
      else                      tryInstantLocalCmd("ce ora e", t, md, false); // silentSeq == 2 -> ora again
      silentSeq = (silentSeq + 1) % 3;
      if (!t.empty()) showLocalReply(t, md.c_str(), now);
    }
    // BOOT button gestures (work offline, no API request): 1 click = listen, 2 clicks = time, 3 clicks = IP
    if (!dn && btnDown) {
      btnDown = false;
      bool stoppedAlarm = alarmStopBtn;
      alarmStopBtn = false;
      if (!stoppedAlarm && now - btnT0 > 30 && now - btnT0 < 1500) { btnClicks++; btnLastUp = now; }
    }
    if (btnClicks > 0 && !dn && now - btnLastUp > 380) {
      int clicks = btnClicks;
      btnClicks = 0;
      std::string t, md;
      if (clicks == 1) {
        if (!askBusy && !utterReady) bootListenSet(now + 6000);
      } else if (clicks == 2) {
        tryInstantLocalCmd("ce ora e", t, md, false);
        if (!t.empty()) showLocalReply(t, md.c_str(), now);
      } else {
        tryInstantLocalCmd("arata ip", t, md, false);
        if (!t.empty()) showLocalReply(t, md.c_str(), now);
      }
    }

    if (!askBusy && !utterReady && webWakeReq.exchange(false)) {
      bootListenSet(now + 6000);
      behavior_on_mic_trigger();
    }
    if (webShowIpReq.exchange(false)) {
      char ipNow[24] = {0};
      net_ip(ipNow, sizeof(ipNow));
      std::string ipTxt = std::string("http://") + ipNow + " | " DESKBOT_HOSTNAME ".local";
      overlay_clear_low();
      {
        MutexGuard lock(stateMux);
        if (lock.locked()) {
          shownText = ipTxt;
          mood = "happy";
        }
      }
      manualMoodUntil = now + 6000;
      behavior_on_mood(moodIdFromName("happy"));
      setSubtitle(ipTxt);
      ESP_LOGI(TAG, "Show IP: %s", ipTxt.c_str());
    }
    if (MutexGuard lock(stateMux, 0); lock.locked()) {
      if (webEyesDirty) {
        deskbot_eyes_cfg_t ec = webEyesReq;
        webEyesDirty = false;
        eyes.setBaseGaze(ec.gx, ec.gy);
        eyes.setScale(ec.scale);
        eyes.setBreathMul(ec.breath);
        eyes.setBlinkMul(ec.blink);
        eyes.setSparkles(ec.spark);
        eyes.setUserCompact(ec.compact);
      }
      if (!webMoodReq.empty()) {
        mood = webMoodReq;
        manualMoodUntil = now + 9000;
        behavior_on_mood(moodIdFromName(mood.c_str()));
        webMoodReq.clear();
      }
      if (!webSubMood.empty()) {
        shownText = webSubReq;
        mood = webSubMood;
        overlay_clear_low();
        if (shownText.empty()) {
          subOn = false;
        } else {
          setSubtitle(shownText);
          manualMoodUntil = now + 9000;
        }
        behavior_on_mood(moodIdFromName(mood.c_str()));
        webSubReq.clear();
        webSubMood.clear();
      }
      if (!webChatReq.empty() && !askBusy && !utterReady) {
        if (askWorkerReady && askSem) {
          askTextReq = webChatReq;
          webChatReq.clear();
          askIsVoice = false;
          askRemoteOnly = false;
          askBusy = true;
          askDone = false;
          remote_ai_begin();
          cam_pause_presence(true);
          xSemaphoreGive(askSem);
        } else {
          webChatReq.clear();
          setSubtitle("Memorie insuficienta");
          cam_pause_presence(micListening);
        }
      }
    }

    if (askBusy && askDone) {
      std::atomic_thread_fence(std::memory_order_seq_cst);
      askBusy = false;
      askDone = false;
      cam_pause_presence(micListening);
      {
        static int lastTotal = 0;
        int tot = ai_http_requests();
        quotaAdd(tot - lastTotal);
        lastTotal = tot;
      }
      bool failedNow = askFailed;
      if (askFailed) { askFailed = false; eyes.confused(); }
      std::string subCopy, moodCopy;
      if (MutexGuard lock(stateMux); lock.locked()) {
        subCopy = shownText;
        if (mood == "think" || mood.empty()) mood = "neutral";
        moodCopy = mood;
      }
      if (failedNow) {
        errStreak++;
        if (errStreak >= 3 || subCopy.find("Limita") != std::string::npos) { anim.trigger(EV_ERROR_REPEAT); errStreak = 0; }
      } else errStreak = 0;
      if (!moodCopy.empty()) {
        behavior_on_mood(moodIdFromName(moodCopy.c_str()));
        manualMoodUntil = now + 9000;
      }
      /* Also clear the old subtitle when the worker finished with empty text
         (e.g. "vizionare"): leaving the previous answer on screen is stale. */
      setSubtitle(subCopy);
      if (remoteChatActive) {
        remoteChatActive = false;
        remote_send_reply(remoteChatId.c_str(), !failedNow, subCopy.c_str(), moodCopy.c_str(),
                          failedNow ? "ai" : nullptr);
        remoteChatId.clear();
      }
      auditStackWatermarks();
    }

    if (utterReady && !askBusy) {
      int n = utterN;
      if (askWorkerReady && askSem) {
        askVoiceSamples = n;
        askIsVoice = true;
        askRemoteOnly = false;
        askBusy = true;          /* before clearing utterReady: micTask must never see
                                    both flags down, or it starts overwriting pcm while
                                    the worker is still reading it for STT */
        utterReady = false;
        askDone = false;
        remote_ai_begin();
        cam_pause_presence(true);
        xSemaphoreGive(askSem);
      } else {
        utterReady = false;
        cam_pause_presence(micListening);
        setSubtitle("Memorie insuficienta");
      }
    }

    /* Boot-time stack audit (60 s) plus a fresh check after every AI request
       (see askBusy && askDone above) so TLS/vision peaks are never missed. */
    if (now > 60000) {
      static bool stacksLogged60s = false;
      if (!stacksLogged60s) { stacksLogged60s = true; auditStackWatermarks(); }
    }

    if (now >= nextFrame) {
      static int64_t lastFrameAt = 0;
      static int64_t fpsWindowAt = 0;
      static uint32_t fpsAccum = 0;
      float dtS = lastFrameAt ? (float)(now - lastFrameAt) * 0.001f : 0.016f;
      lastFrameAt = now;

      behavior_frame_t bf;
      behavior_tick(&bf);
      overlay_tick();

      overlay_t ovl;
      if (overlay_pop_current(&ovl)) {
        const char *om = moodNameFromId(ovl.mood);
        if (MutexGuard lock(stateMux, 0); lock.locked()) {
          shownText = ovl.text;
          mood = om;
        }
        /* Hold the overlay's mood briefly: otherwise behavior_tick() overwrites
           it on this very frame (e.g. the thermal-critical "surprised" alert). */
        manualMoodUntil = now + 6000;
        behavior_on_mood(ovl.mood);
        setSubtitle(ovl.text);
      }

      deskbot_presence_t pr = cam_presence();
      if (cam_take_arrival()) pr.arrived = true;   /* web /api/status reads must not eat this event */
      const bool paused = (bf.dim != 0);           /* "mod noapte": presence must not wake the face */
      if (!paused) {
        if (pr.arrived) {
          greetUntil = now + 4000;
          waveCooldown = now + 15000;
        } else if (pr.moving && pr.diff >= 20 && now >= waveCooldown) {
          greetUntil = now + 2200;
          waveCooldown = now + 15000;
        }
        if (pr.moving) {
          eyes.lookAt(pr.x, pr.y);
        }
      } else {
        greetUntil = 0;
      }

      std::string face;
      if (paused) {
        face = "sleepy";
      } else if (askBusy) {
        face = "think";
      } else if (now < manualMoodUntil) {
        if (MutexGuard lock(stateMux, 0); lock.locked()) {
          face = mood;
        } else {
          face = moodNameFromId(bf.mood);
        }
      } else if (now < greetUntil) {
        face = "happy";
      } else {
        face = moodNameFromId(bf.mood);
        if (pr.away && face == "neutral") face = "sleepy";
      }
      if (MutexGuard lock(stateMux, 0); lock.locked()) {
        activeFace = face;
      }

      eyes.setListening(micListening || bootListenActive(now));
      eyes.setExpression(exprFromMoodName(face.c_str()));
      eyes.tick((uint32_t)now);

      // ---- animation pack: which animation plays now (causes -> anim_pack.h) ----
      {
        bool busy = micListening || askBusy || bootListenActive(now);
        int pe = 0, pa = 0, pb = 0;
        if (takeAnimEvent(&pe, &pa, &pb)) anim.trigger((AnimEvent)pe, pa, pb);
        if (!paused && pr.arrived && (!anim.active() || anim.sleeping())) anim.trigger(EV_PERSON_ARRIVED);
        if (subtitleFresh) {
          subtitleFresh = false;
          /* every new subtitle is user-visible activity: it must also reset the
             "nobody around" timer, otherwise a web/manual message would wake
             the robot and it would fall asleep again as soon as the anim ends */
          awayAt = 0;
          boredDone = false;
          /* Never wake on the subtitle that IS the sleep/night order: the robot
             used to cancel "noapte buna"/"mod noapte" on the very next frame. */
          bool wakeOk = (int32_t)((uint32_t)now - noWakeUntilMs.load()) >= 0;
          if (anim.sleeping() && !paused && wakeOk) anim.trigger(EV_WAKE);
        }
        if (anim.sleeping() && ((!paused && pr.moving) || busy)) anim.trigger(EV_WAKE);
        // Fixed alarm: rings for at most 60 s, stopped by BOOT or voice.
        int64_t alarmUntil = 0;
        if (alarmRingPoll(now, &alarmUntil)) {
          ESP_LOGI(TAG, "Alarma oprita dupa 60 s");
        }
        bool alarmRingingNow = alarmUntil != 0;
        if (alarmRingWasActive && !alarmRingingNow) {
          if (timerRingUntil == 0 && anim.id() == AN_ALARM) anim.stop();
        }
        alarmRingWasActive = alarmRingingNow;
        if (!alarmRingingNow && alarmEnabled.load() && now - lastAlarmClockCheck >= 1000) {
          lastAlarmClockCheck = now;
          time_t tt = time(NULL);
          struct tm lt;
          if (tt >= 1700000000 && localtime_r(&tt, &lt) != nullptr) {
            int32_t dayKey = alarm_day_key(lt.tm_year + 1900, lt.tm_mon + 1, lt.tm_mday);
            fixed_alarm_t snap = alarmSnapshot();
            if (fixed_alarm_due(snap, lt.tm_hour, lt.tm_min, dayKey)) {
              alarmLock();
              snap = alarmSnapshot();
              bool fire = false;
              if (!alarmRingActive(now) && fixed_alarm_due(snap, lt.tm_hour, lt.tm_min, dayKey)) {
                fire = true;
                bool wasDaily = snap.daily;
                fixed_alarm_mark_fired(snap, dayKey);
                alarmStoreLocked(snap);
                alarmPersistLocked(snap);
                alarmRingStart(now + 60000);
                ESP_LOGW(TAG, "Alarma %02d:%02d (%s)", (int)lt.tm_hour, (int)lt.tm_min,
                         wasDaily ? "zilnica" : "o data");
              }
              alarmUnlock();
              if (fire) {
                alarmRingingNow = true;
                alarmRingWasActive = true;
                anim.trigger(EV_TIMER, 1);
                setSubtitle("Alarma!");
              }
            }
          }
        }
        if (confirm_pending() && confirm_tick(now) == CONFIRM_EXPIRED) {
          setSubtitle("Am anulat: nu ai raspuns.");
        }
        if (timerAtSec && now / 1000 >= timerAtSec) {                                   // timer finished: bell rings until you speak / press BOOT (max 30 s)
          timerCancel(); timerRingUntil = now + 30000;
          anim.trigger(EV_TIMER, 1);
          setSubtitle("Timer gata!");
        }
        if (timerAtSec) {                                                       // last 3 s: one big digit per second
          static int32_t lastLeft = -1;
          static int64_t lastTimerFlush = 0;
          int32_t left = timerAtSec - (int32_t)(now / 1000);
          if (left != lastLeft) {
            if (left > 0 && left <= 3) anim.trigger(EV_COUNTDOWN, (int)left);
            lastLeft = left;
          }
          /* Persist the REMAINING seconds (not the original duration) so a
             reboot resumes the timer where it was, with at most 60 s drift.
             This must run even when the visible digit did not change (e.g. a
             new timer with the same duration as the previous one). */
          if (lastTimerFlush == 0 || now - lastTimerFlush >= 60000) {
            lastTimerFlush = now;
            timerPersist(left > 0 ? left : 0);
          }
        }
        if (timerRingUntil && (now >= timerRingUntil || (anim.id() == AN_ALARM && busy))) {
          timerRingUntil = 0;
          if (anim.id() == AN_ALARM && !alarmRingActive(now)) anim.stop();
        }
        /* animation picked in the panel: looping ones are cut after 5 s */
        static int webAnim = -1;
        static int64_t webAnimUntil = 0;
        int req = webAnimReq.exchange(-1);
        if (req >= 0 && anim.start((AnimId)req)) { webAnim = req; webAnimUntil = now + 5000; }
        if (webAnim >= 0 && (now >= webAnimUntil || anim.id() != (AnimId)webAnim)) {
          if (anim.id() == (AnimId)webAnim) anim.stop();
          webAnim = -1;
        }
        if (askBusy) {                                                         // waiting for the cloud
          if (!askSince) askSince = now;
          if (visionBusy) { if (anim.id() != AN_SCAN) anim.trigger(EV_VISION); }
          else if (now - askSince > 800 && !anim.active()) anim.trigger(EV_THINKING);
        } else {
          askSince = 0;
          if (webAnim < 0 && (anim.id() == AN_LOADING || anim.id() == AN_SCAN)) anim.stop();
        }
        if (anim.id() == AN_MIC) { float l = (audio_last_level() - noiseFloor) / 2500.0f; anim.setLevel(l < 0 ? 0 : (l > 1 ? 1 : l)); }
        if (micListening) { if (!anim.active()) anim.trigger(EV_LISTEN); }
        else if (webAnim < 0 && anim.id() == AN_MIC) anim.stop();
        if (busy) { awayAt = 0; boredDone = false; }
        if (pr.away && !anim.active()) {                                       // nobody around: bored after ~4 min, asleep after ~10 min
          if (!awayAt) awayAt = now;
          int64_t aw = now - awayAt;
          if (aw > 600000) anim.trigger(EV_SLEEP);
          else if (aw > 240000 && !boredDone) { boredDone = true; anim.trigger(EV_BORED); }
        } else if (!pr.away) { awayAt = 0; boredDone = false; }
        if (!net_connected()) {                                                // WiFi lost for >6 s: glitch until it is back
          if (!netDownSince) netDownSince = now;
          else if (now - netDownSince > 6000 && !netLostShown && !anim.active()) { anim.trigger(EV_NET_LOST, 1); netLostShown = true; }
        } else {
          if (netLostShown && anim.id() == AN_GLITCH) anim.stop();
          netDownSince = 0; netLostShown = false;
        }
        /* The ringing alarm owns the screen: listening/wake events must not hide it. */
        keepAlarmAnim(anim, alarmRingingNow);
        anim.tick((uint32_t)now);
      }
      /* any input keeps the panel at full brightness: the robot must feel awake
         the instant you speak, touch it or move in front of the camera */
      bool webTouched = webActivity.exchange(false);
      if ((!paused && (pr.arrived || pr.moving)) || micListening || askBusy || webTouched) {
        power_touch(&s_power, now);
      }

      eyes.setSpeaking(subOn);
      if (anim.active()) { anim.render(); subT = now; }                        // subtitle waits until the animation is over
      else { eyes.render(); drawSubtitle(now); }

      /* HUD last: the face owns the middle band, the HUD lives on row 0..9 */
      HudState hs;
      hs.wifi_known   = net_connected();
      hs.rssi         = net_rssi();
      hs.mic_on       = micListening;
      hs.mic_level    = ease::clampf(audio_last_level() / 2500.0f, 0.0f, 1.0f);
      hs.listening    = micListening || bootListenActive(now);
      hs.timer_left_s = timerAtSec ? (int32_t)(timerAtSec - (int32_t)(now / 1000)) : -1;
      if (timerAtSec && hs.timer_left_s < 0) hs.timer_left_s = 0;
      hs.thermal      = (int)thermal_state();
      hs.busy         = askBusy;
      hs.away         = pr.away;
      hud::draw(gfx, hs, (uint32_t)now);
      timerLeftS = hs.timer_left_s;

      /* adaptive pacing + smooth dimming: 60 fps when reacting, 30 fps idle,
         15 fps sleepy, and the contrast follows the same curve */
      static int pendingBright = -1;
      static int64_t pendingBrightAt = 0;
      if (brightReq.load() >= 0) {
        int pct = brightReq.exchange(-1);
        power_set_ceiling(&s_power, 0.08f + (float)pct / 100.0f * 0.92f);
        pendingBright = pct;                  /* arm the debounce below */
        pendingBrightAt = now;
      }
      /* Persist 400 ms after the slider settles instead of on every frame: an
         NVS write on the 60 fps loop stalls the whole panel while dragging. */
      if (pendingBright >= 0 && now - pendingBrightAt >= 400) {
        config_set_int("bright", pendingBright);
        pendingBright = -1;
      }
      power_tick(&s_power, now, face == "sleepy", dtS);
      display_set_contrast(power_contrast(&s_power));
      display_flush(gfx.fb, false);

      framesTotal++;
      if (dtS > 0.100f) framesSkipped++;      // a stall longer than 100 ms
      fpsAccum++;
      if (!fpsWindowAt) fpsWindowAt = now;
      if (now - fpsWindowAt >= 1000) {
        uint32_t ms = (uint32_t)(now - fpsWindowAt);
        if (ms) fpsNow = fpsAccum * 1000u / ms;
        fpsAccum = 0;
        fpsWindowAt = now;
      }

      uint32_t iv = s_power.frame_interval_ms ? s_power.frame_interval_ms : (1000u / POWER_FPS_ACTIVE);
      nextFrame = now + (int64_t)iv;
    }
    } catch (const std::bad_alloc &) {
      ESP_LOGE(TAG, "UI loop: insufficient memory");
    } catch (...) {
      ESP_LOGE(TAG, "UI loop iteration failed");
    }

    vTaskDelay(1);
  }
}
