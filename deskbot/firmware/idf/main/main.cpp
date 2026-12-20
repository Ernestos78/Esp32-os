// SPDX-License-Identifier: GPL-3.0-or-later
#include <string>
#include <vector>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "nvs_flash.h"
#include "esp_timer.h"
#include "esp_heap_caps.h"
#include "esp_psram.h"
#include "esp_system.h"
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
#include "cam.h"
#include "thermal.h"
#include "behavior.h"
#include "overlay.h"
#include "ota.h"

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

static int16_t *pcm = nullptr;
static int maxSamples = RATE * MAX_SECONDS;
static float noiseFloor = 400.0f;

static volatile bool micListening = false;
static volatile bool utterReady = false;
static volatile int  utterN = 0;
static volatile int64_t bootListenUntil = 0;

static volatile bool askBusy = false, askDone = false, askFailed = false;
static std::string shownText, mood = "neutral";
static std::vector<std::string> subLines;
static size_t subPage = 0;
static int64_t subT = 0;
static bool subOn = false;
static int64_t greetUntil = 0;
static int64_t waveCooldown = 0;
static int64_t manualMoodUntil = 0;
static std::string activeFace = "neutral";
static bool gCamReady = false;
static bool gMicReady = false;
static SemaphoreHandle_t stateMux = nullptr;
static SemaphoreHandle_t askSem = nullptr;
static bool askWorkerReady = false;
static volatile bool askIsVoice = false;
static volatile int askVoiceSamples = 0;
static std::string askTextReq;
static std::string webMoodReq, webSubReq, webSubMood, webChatReq;
static volatile bool webWakeReq = false, webShowIpReq = false;
static volatile bool webEyesDirty = false;
static deskbot_eyes_cfg_t webEyesReq = {0.0f, 0.0f, 1.0f, 1.0f, 1.0f, true, false};

#define RTC_STAGE_MAGIC 0xDB07BEEFu
RTC_NOINIT_ATTR static uint32_t rtcStageMagic;
RTC_NOINIT_ATTR static char rtcStage[32];
static char lastCrashStage[32] = "";
static inline void setStage(const char *s) {
  if (!s) return;
  rtcStageMagic = RTC_STAGE_MAGIC;
  strncpy(rtcStage, s, sizeof(rtcStage) - 1);
  rtcStage[sizeof(rtcStage) - 1] = '\0';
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

static void setSubtitle(const std::string &raw) {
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

static bool bootHeld(int ms) {
  if (gpio_get_level(BOOT_GPIO) != 0) return false;
  int64_t t0 = nowMs();
  while (gpio_get_level(BOOT_GPIO) == 0) {
    if (nowMs() - t0 > ms) return true;
    vTaskDelay(pdMS_TO_TICKS(20));
  }
  return false;
}

static void micTask(void *) {
  int chunk = wake_chunk();
  size_t wbytes = (size_t)chunk * sizeof(int16_t);
  size_t alignBytes = (wbytes + 15u) & ~15u;
  int16_t *wbuf = (int16_t *)heap_caps_aligned_alloc(16, alignBytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  if (!wbuf) wbuf = (int16_t *)heap_caps_aligned_alloc(16, alignBytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!wbuf) wbuf = (int16_t *)malloc(wbytes);
  bool resume = true;

  for (;;) {
    if (!wbuf || !pcm) { vTaskDelay(pdMS_TO_TICKS(100)); continue; }
    if (askBusy || utterReady) { vTaskDelay(pdMS_TO_TICKS(20)); resume = true; continue; }

    int64_t now = nowMs();
    if (now < bootListenUntil) {
      bootListenUntil = 0;
      setStage("AUDIO_REC");
      micListening = true;
      behavior_on_mic_trigger();
      cam_pause_presence(true);
      int n = audio_record(pcm, maxSamples, 2500, &noiseFloor);
      micListening = false;
      cam_pause_presence(askBusy);
      setStage("IDLE");
      if (n > RATE / 3) { utterN = n; utterReady = true; }
      resume = true;
      continue;
    }

    if (cfg.wake == 1) {
      vTaskDelay(pdMS_TO_TICKS(20));
      resume = true;
      continue;
    }

    if (cfg.wake == 0) {
      if (resume) { for (int i = 0; i < 3; i++) audio_read(wbuf, chunk); resume = false; }
      float lvl = audio_read(wbuf, chunk);
      if (lvl < 0) { vTaskDelay(pdMS_TO_TICKS(20)); continue; }
      noiseFloor += (lvl - noiseFloor) * 0.01f;
      setStage("WAKE_DETECT");
      if (wake_detect(wbuf)) {
        setStage("WAKE_HIT");
        ESP_LOGI(TAG, "Wake word 'Hi ESP' detectat!");
        micListening = true;
        behavior_on_mic_trigger();
        cam_pause_presence(true);
        setStage("AUDIO_REC");
        int n = audio_record(pcm, maxSamples, 2500, &noiseFloor);
        micListening = false;
        cam_pause_presence(askBusy || n > RATE / 3);
        if (n > RATE / 3) { utterN = n; utterReady = true; }
        setStage("IDLE");
        resume = true;
      } else {
        setStage("IDLE");
      }
      vTaskDelay(pdMS_TO_TICKS(2));
      continue;
    }

    int n = audio_record(pcm, maxSamples, 2000, &noiseFloor);
    if (n > RATE / 3) { utterN = n; utterReady = true; }
  }
}

static void copyCfgSafe(deskbot_cfg_t *out) {
  if (!out) return;
  if (stateMux && xSemaphoreTake(stateMux, pdMS_TO_TICKS(50)) == pdTRUE) {
    *out = cfg;
    xSemaphoreGive(stateMux);
  } else {
    *out = cfg;
  }
}

static bool tryInstantLocalCmd(const std::string &heard, std::string &outText, std::string &outMood, bool allowSntpWait) {
  std::string n = norm_text(heard);
  deskbot_cfg_t snapCfg;
  copyCfgSafe(&snapCfg);

  if (n.find("trezeste pc") != std::string::npos || n.find("porneste pc") != std::string::npos ||
      n.find("wake pc") != std::string::npos || n.find("wake on lan") != std::string::npos ||
      n == "wol") {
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

  if (n == "ip" || n.find("care e ip") != std::string::npos || n.find("adresa ip") != std::string::npos ||
      n.find("ce ip") != std::string::npos || n.find("ce retea") != std::string::npos ||
      n.find("show ip") != std::string::npos || n.find("arata ip") != std::string::npos) {
    char ipbuf[24] = {0};
    net_ip(ipbuf, sizeof(ipbuf));
    outText = std::string("IP: ") + ipbuf + " (" DESKBOT_HOSTNAME ".local)";
    outMood = "happy";
    return true;
  }

  if (n == "ceas" || n == "ora" || n.find("cat e ceasul") != std::string::npos ||
      n.find("ce ora") != std::string::npos || n.find("cat este ora") != std::string::npos) {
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
    } else {
      outText = "Nu stiu inca ora.";
      outMood = "sad";
    }
    return true;
  }

  return false;
}

static bool handleLocalCmd(const std::string &heard, std::string &outText, std::string &outMood) {
  if (tryInstantLocalCmd(heard, outText, outMood, true)) {
    return true;
  }
  deskbot_cfg_t snapCfg;
  copyCfgSafe(&snapCfg);

  bool needVision = false;
  vision_mode_t vMode = VISION_SEE;
  char localBuf[96] = {0};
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
    if (!cam_photo(&jpg, &len)) { outText = "Poza a esuat."; outMood = "sad"; return true; }
    std::string raw, err;
    setStage("ASK_VISION");
    bool ok = ai_vision(&snapCfg, jpg, len, ai_vision_prompt(vMode), raw, err);
    free(jpg);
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
    if (!cam_photo(&jpg, &len)) { outText = "Poza a esuat."; outMood = "sad"; return true; }
    std::string raw, err;
    setStage("ASK_VISION");
    bool ok = ai_vision(&snapCfg, jpg, len, ai_vision_prompt(isRead ? VISION_READ : VISION_SEE), raw, err);
    free(jpg);
    if (!ok) { outText = err; outMood = "sad"; askFailed = true; }
    else     { parse_mood_reply(raw, outMood, outText); }
    return true;
  }
  return false;
}

static void setMoodAndText(const std::string &newText, const std::string &newMood) {
  if (stateMux && xSemaphoreTake(stateMux, pdMS_TO_TICKS(50)) == pdTRUE) {
    shownText = newText;
    mood = newMood;
    xSemaphoreGive(stateMux);
  } else {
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

static void webGetStatus(deskbot_web_status_t *out) {
  if (!out) return;
  memset(out, 0, sizeof(*out));
  net_ip(out->ip, sizeof(out->ip));
  snprintf(out->mdns, sizeof(out->mdns), "%s.local", DESKBOT_HOSTNAME);
  snprintf(out->ssid, sizeof(out->ssid), "%s", cfg.ssid);
  if (stateMux && xSemaphoreTake(stateMux, pdMS_TO_TICKS(20)) == pdTRUE) {
    snprintf(out->mood, sizeof(out->mood), "%s", activeFace.c_str());
    snprintf(out->subtitle, sizeof(out->subtitle), "%s", shownText.c_str());
    snprintf(out->ai_provider, sizeof(out->ai_provider), "%s", cfg.ai_provider[0] ? cfg.ai_provider : "auto");
    snprintf(out->ai_model, sizeof(out->ai_model), "%s", cfg.ai_model);
    snprintf(out->vis_model, sizeof(out->vis_model), "%s", cfg.vis_model);
    out->cam_mode = cfg.cam_mode;
    xSemaphoreGive(stateMux);
  }
  out->rssi = net_rssi();
  out->wake_mode = cfg.wake;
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
  out->sh1106 = (cfg.sh1106 != 0);
  out->mirror = (cfg.mirror != 0);
  out->sub_on = subOn;
  out->ask_worker_ok = askWorkerReady;
  out->has_groq = (cfg.groq_key[0] != '\0');
  out->has_gemini = (cfg.gemini_key[0] != '\0');
  out->has_mac = (cfg.mac[0] != '\0');
}

static void webSetMood(const char *m) {
  if (!m || !stateMux) return;
  if (xSemaphoreTake(stateMux, pdMS_TO_TICKS(50)) == pdTRUE) {
    webMoodReq = m;
    xSemaphoreGive(stateMux);
  }
}

static void webSetSubtitle(const char *text, const char *m) {
  if (!stateMux) return;
  if (xSemaphoreTake(stateMux, pdMS_TO_TICKS(50)) == pdTRUE) {
    webSubReq = text ? text : "";
    webSubMood = (m && m[0]) ? m : "happy";
    xSemaphoreGive(stateMux);
  }
}

static void webTriggerWake(void) { webWakeReq = true; }
static void webTriggerShowIp(void) { webShowIpReq = true; }

static void webQueueChat(const char *message) {
  if (!message || !stateMux) return;
  if (xSemaphoreTake(stateMux, pdMS_TO_TICKS(50)) == pdTRUE) {
    webChatReq = message;
    xSemaphoreGive(stateMux);
  }
}

static void webGetCfg(deskbot_cfg_t *out) { copyCfgSafe(out); }

static void webSetModel(const char *provider, const char *model, const char *visModel) {
  std::string pv = (provider && provider[0]) ? provider : "auto";
  if (pv != "groq" && pv != "gemini") pv = "auto";
  std::string md = (model && strcmp(model, "auto") != 0) ? model : "";
  std::string vm = (visModel && strcmp(visModel, "auto") != 0) ? visModel : "";
  if (stateMux && xSemaphoreTake(stateMux, pdMS_TO_TICKS(50)) == pdTRUE) {
    snprintf(cfg.ai_provider, sizeof(cfg.ai_provider), "%s", pv.c_str());
    snprintf(cfg.ai_model, sizeof(cfg.ai_model), "%s", md.c_str());
    snprintf(cfg.vis_model, sizeof(cfg.vis_model), "%s", vm.c_str());
    xSemaphoreGive(stateMux);
  }
  config_set_str("aiprov", pv.c_str());
  config_set_str("aimodel", md.c_str());
  config_set_str("vismodel", vm.c_str());
}

static void webSetCamMode(int mode) {
  if (mode < 0 || mode > 2) mode = 0;
  if (stateMux && xSemaphoreTake(stateMux, pdMS_TO_TICKS(50)) == pdTRUE) {
    cfg.cam_mode = mode;
    xSemaphoreGive(stateMux);
  }
  config_set_int("cammode", mode);
  cam_set_mode(mode);
}

static void webSetEyes(const deskbot_eyes_cfg_t *ec) {
  if (!ec) return;
  if (stateMux && xSemaphoreTake(stateMux, pdMS_TO_TICKS(50)) == pdTRUE) {
    webEyesReq = *ec;
    webEyesDirty = true;
    xSemaphoreGive(stateMux);
  } else {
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
  if (low.size() < 2 || low.find("vizionare") != std::string::npos || low.find("subtitr") != std::string::npos) {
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
    behavior_on_ai_start();
    if (askIsVoice) {
      int n = askVoiceSamples;
      processAskVoice(n);
    } else {
      std::string msg;
      if (stateMux && xSemaphoreTake(stateMux, pdMS_TO_TICKS(50)) == pdTRUE) {
        msg = askTextReq;
        askTextReq.clear();
        xSemaphoreGive(stateMux);
      }
      processAskText(msg);
    }
    behavior_on_ai_done();
    setStage("IDLE");
    cam_pause_presence(false);
    askDone = true;
  }
}

static void ota_verify_task(void *arg) {
  (void)arg;
  const int64_t deadline_ms = 90000;
  int64_t start = esp_timer_get_time() / 1000;

  while (true) {
    vTaskDelay(pdMS_TO_TICKS(2000));
    int64_t elapsed = esp_timer_get_time() / 1000 - start;
    deskbot_cfg_t c; config_load(&c);

    if (!config_has_wifi(&c)) {
      ota_mark_healthy();
      ESP_LOGI("ota", "AP-only boot verified healthy");
      vTaskDelete(NULL);
      return;
    }
    if (net_connected()) {
      ota_mark_healthy();
      ESP_LOGI("ota", "verified healthy after %lld ms", (long long)elapsed);
      vTaskDelete(NULL);
      return;
    }
    if (elapsed >= deadline_ms) {
      ESP_LOGE("ota", "WiFi down after %lld ms — rolling back", (long long)elapsed);
      vTaskDelay(pdMS_TO_TICKS(1000));
      esp_restart();
    }
  }
}

extern "C" void app_main(void) {
  esp_reset_reason_t rr = esp_reset_reason();
  if (rtcStageMagic == RTC_STAGE_MAGIC && rtcStage[0] >= 32 && rtcStage[0] < 127) {
    strncpy(lastCrashStage, rtcStage, sizeof(lastCrashStage) - 1);
    lastCrashStage[sizeof(lastCrashStage) - 1] = '\0';
  }
  setStage("BOOT");
  ESP_LOGW(TAG, "Reset reason=%d | ultima etapa=%s", (int)rr, lastCrashStage[0] ? lastCrashStage : "-");
  esp_err_t ret = nvs_flash_init();
  if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
    ESP_ERROR_CHECK(nvs_flash_erase());
    ESP_ERROR_CHECK(nvs_flash_init());
  }

  thermal_init();
  overlay_init();
  behavior_init();
  ota_init();

  if (ota_pending_verify()) {
    xTaskCreate(ota_verify_task, "ota_v", 3072, NULL, 3, NULL);
  }

  gpio_reset_pin(BOOT_GPIO);
  gpio_set_direction(BOOT_GPIO, GPIO_MODE_INPUT);
  gpio_set_pull_mode(BOOT_GPIO, GPIO_PULLUP_ONLY);

  stateMux = xSemaphoreCreateMutex();
  askSem = xSemaphoreCreateBinary();
  if (askSem) {
    if (xTaskCreate(askWorker, "ask", 16384, nullptr, 1, nullptr) == pdPASS ||
        xTaskCreate(askWorker, "ask", 12288, nullptr, 1, nullptr) == pdPASS) {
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
  config_drive_pins(&cfg);
  vTaskDelay(pdMS_TO_TICKS(50));

  display_init(cfg.sda, cfg.scl, cfg.sh1106 != 0);
  showStatus("Deskbot ESP-IDF", "BOOT 3s = setup");
  vTaskDelay(pdMS_TO_TICKS(1500));
  if (bootHeld(3000)) portal_run("Setup (BOOT)");

  pcm = (int16_t *)heap_caps_malloc((size_t)maxSamples * sizeof(int16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!pcm) {
    maxSamples = RATE * 2;
    pcm = (int16_t *)malloc((size_t)maxSamples * sizeof(int16_t));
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

  if (!config_has_wifi(&cfg)) portal_run("Nu e WiFi setat");
  showStatus("Conectare WiFi...", cfg.ssid);

  char why[128] = {0};
  if (!net_connect(cfg.ssid, cfg.pass, 15000, why, sizeof(why)) &&
      !net_connect(cfg.ssid, cfg.pass, 15000, why, sizeof(why))) {
    showStatus("WiFi nu merge", why);
    vTaskDelay(pdMS_TO_TICKS(2500));
    portal_run(why);
  }

  net_start_sntp();
  net_start_mdns(DESKBOT_HOSTNAME);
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
  };
  webserver_start(&webHooks);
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
    if (xTaskCreatePinnedToCore(micTask, "mic", 16384, nullptr, 1, nullptr, 1) != pdPASS) {
      xTaskCreatePinnedToCore(micTask, "mic", 12288, nullptr, 1, nullptr, 1);
    }
  }
  if (camReady) cam_start_presence(cfg.mirror != 0);

  int64_t nextFrame = nowMs();
  bool btnDown = false;
  int64_t btnT0 = 0;

  for (;;) {
    int64_t now = nowMs();

    bool dn = (gpio_get_level(BOOT_GPIO) == 0);
    if (dn && !btnDown) { btnDown = true; btnT0 = now; }
    if (dn && btnDown && now - btnT0 > 3000) portal_run("Setup (BOOT)");
    if (!dn && btnDown) {
      btnDown = false;
      if (now - btnT0 > 30 && now - btnT0 < 1500 && !askBusy && !utterReady) {
        bootListenUntil = now + 6000;
      }
    }

    if (webWakeReq && !askBusy && !utterReady) {
      webWakeReq = false;
      bootListenUntil = now + 6000;
      behavior_on_mic_trigger();
    }
    if (webShowIpReq) {
      webShowIpReq = false;
      char ipbuf[24] = {0};
      net_ip(ipbuf, sizeof(ipbuf));
      std::string ipTxt = std::string("http://") + ipbuf + " | " DESKBOT_HOSTNAME ".local";
      overlay_clear_low();
      if (stateMux && xSemaphoreTake(stateMux, pdMS_TO_TICKS(20)) == pdTRUE) {
        shownText = ipTxt;
        mood = "happy";
        xSemaphoreGive(stateMux);
      }
      manualMoodUntil = now + 6000;
      behavior_on_mood(moodIdFromName("happy"));
      setSubtitle(ipTxt);
      ESP_LOGI(TAG, "Show IP: %s", ipTxt.c_str());
    }
    if (stateMux && xSemaphoreTake(stateMux, 0) == pdTRUE) {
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
          askBusy = true;
          askDone = false;
          cam_pause_presence(true);
          xSemaphoreGive(askSem);
        } else {
          webChatReq.clear();
          setSubtitle("Memorie insuficienta");
        }
      }
      xSemaphoreGive(stateMux);
    }

    if (askBusy && askDone) {
      askBusy = false;
      askDone = false;
      cam_pause_presence(micListening);
      if (askFailed) { askFailed = false; eyes.confused(); }
      std::string subCopy, moodCopy;
      if (stateMux && xSemaphoreTake(stateMux, pdMS_TO_TICKS(20)) == pdTRUE) {
        subCopy = shownText;
        if (mood == "think" || mood.empty()) mood = "neutral";
        moodCopy = mood;
        xSemaphoreGive(stateMux);
      }
      if (!moodCopy.empty()) {
        behavior_on_mood(moodIdFromName(moodCopy.c_str()));
        manualMoodUntil = now + 9000;
      }
      if (!subCopy.empty()) setSubtitle(subCopy);
    }

    if (utterReady && !askBusy) {
      int n = utterN;
      utterReady = false;
      if (askWorkerReady && askSem) {
        askVoiceSamples = n;
        askIsVoice = true;
        askBusy = true;
        askDone = false;
        cam_pause_presence(true);
        xSemaphoreGive(askSem);
      } else {
        setSubtitle("Memorie insuficienta");
      }
    }

    if (now >= nextFrame) {
      nextFrame += 25;
      if (now > nextFrame + 100) nextFrame = now + 25;

      behavior_frame_t bf;
      behavior_tick(&bf);
      overlay_tick();

      overlay_t ovl;
      if (overlay_pop_current(&ovl)) {
        const char *om = moodNameFromId(ovl.mood);
        if (stateMux && xSemaphoreTake(stateMux, 0) == pdTRUE) {
          shownText = ovl.text;
          mood = om;
          xSemaphoreGive(stateMux);
        }
        setSubtitle(ovl.text);
      }

      deskbot_presence_t pr = cam_presence();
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

      std::string face;
      if (askBusy) {
        face = "think";
      } else if (now < manualMoodUntil) {
        if (stateMux && xSemaphoreTake(stateMux, 0) == pdTRUE) {
          face = mood;
          xSemaphoreGive(stateMux);
        } else {
          face = moodNameFromId(bf.mood);
        }
      } else if (now < greetUntil) {
        face = "happy";
      } else {
        face = moodNameFromId(bf.mood);
        if (pr.away && face == "neutral") face = "sleepy";
      }
      if (stateMux && xSemaphoreTake(stateMux, 0) == pdTRUE) {
        activeFace = face;
        xSemaphoreGive(stateMux);
      }

      eyes.setListening(micListening || (now < bootListenUntil));
      eyes.setExpression(exprFromMoodName(face.c_str()));
      eyes.tick((uint32_t)now);
      eyes.render();
      drawSubtitle(now);
      display_flush(gfx.fb, false);
    }

    vTaskDelay(pdMS_TO_TICKS(5));
  }
}
