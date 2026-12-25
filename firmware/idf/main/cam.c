#include "cam.h"
#include "config.h"
#include "esp_camera.h"
#include "img_converters.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include <stdlib.h>
#include <string.h>
#include "thermal.h"
#include "behavior.h"
#include "overlay.h"

static const char *TAG = "cam";
static const char *TAG_CAM = "cam";

/* This file is C, so it cannot call mem::alloc(); keep the same policy here:
   PSRAM first, internal RAM as the fallback. Free with heap_caps_free(). */
static void *cam_alloc(size_t n) {
  void *p = heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!p) p = heap_caps_malloc(n, MALLOC_CAP_8BIT);
  return p;
}
static bool ok = false;
static TaskHandle_t presHandle = NULL;
static volatile bool camVFlip = false;
static volatile bool camHMirror = false;
static volatile int camMode = 0; // 0=Eco (duty-cycle standby), 1=Doar la poza (0C standby), 2=Continuu (10MHz)
static volatile bool camSleeping = false;
static SemaphoreHandle_t camMtx = NULL;
static portMUX_TYPE presSpin = portMUX_INITIALIZER_UNLOCKED;
static deskbot_presence_t pres = {0};
static int64_t lastMoveUs = 0;
static bool wasAway = false;
static volatile bool presPaused = false;

// 0x3008 bit 6 (0x40) is the software power-down register of the OV5640/OV3660.
// Other sensors (OV2640, ...) do not implement it: lying about camSleeping here made
// cam_photo() skip the wake-up and every capture failed in "photo only" mode.
static bool sensor_has_powerdown(const sensor_t *sn) {
  return sn && sn->set_reg && (sn->id.PID == 0x5640 || sn->id.PID == 0x3660);
}

static void sensor_sleep_locked(sensor_t *sn, bool sleep) {
  if (!sensor_has_powerdown(sn)) {
    camSleeping = false;
    return;
  }
  /* Only claim the new power state if the I2C write really landed. */
  if (sn->set_reg(sn, 0x3008, 0x40, sleep ? 0x40 : 0x00) == 0) camSleeping = sleep;
}

void cam_sensor_standby(void) {
  sensor_t *s = esp_camera_sensor_get();
  if (!sensor_has_powerdown(s)) {
    camSleeping = false;
    return;
  }
  if (s->set_reg(s, 0x3008, 0xFF, 0x42) == 0) camSleeping = true;
  else camSleeping = false;
}

typedef struct {
  uint8_t  prev[12][16];
  uint8_t  diff_streak;
  int64_t  last_presence_ms;
  int64_t  last_trigger_ms;
  bool     confirmed;
  bool     initialized;
  uint8_t  centroid_x;
  uint8_t  centroid_y;
} presence_state_t;

static presence_state_t g_presence;

bool presence_update(const uint8_t *y_plane, int w, int h) {
  if (!y_plane || w <= 0 || h <= 0) return false;
  uint8_t grid[12][16];
  for (int gy = 0; gy < 12; gy++) {
    int y0 = (gy * h) / 12, y1 = ((gy + 1) * h) / 12;
    for (int gx = 0; gx < 16; gx++) {
      int x0 = (gx * w) / 16, x1 = ((gx + 1) * w) / 16;
      uint32_t sum = 0; int n = 0;
      for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++) { sum += y_plane[y * w + x]; n++; }
      grid[gy][gx] = (uint8_t)(n ? sum / n : 0);
    }
  }
  if (!g_presence.initialized) {
    memcpy(g_presence.prev, grid, sizeof(grid));
    g_presence.initialized = true;
    return false;
  }
  int thresh = g_presence.confirmed ? 15 : 25;
  int diff = 0, sx = 0, sy = 0, sw = 0;
  for (int gy = 0; gy < 12; gy++) {
    for (int gx = 0; gx < 16; gx++) {
      int d = abs((int)grid[gy][gx] - (int)g_presence.prev[gy][gx]);
      if (d > thresh) { diff++; sx += gx; sy += gy; sw++; }
    }
  }
  memcpy(g_presence.prev, grid, sizeof(grid));
  int64_t now = esp_timer_get_time() / 1000;
  if (diff >= 3) g_presence.diff_streak++;
  else           g_presence.diff_streak = 0;
  bool detected = false;
  if (g_presence.diff_streak >= 3) {
    g_presence.confirmed = true;
    g_presence.last_presence_ms = now;
    if (sw > 0) {
      g_presence.centroid_x = (uint8_t)(sx / sw);
      g_presence.centroid_y = (uint8_t)(sy / sw);
    }
    detected = true;
  } else if (g_presence.confirmed && now - g_presence.last_presence_ms > 2000) {
    g_presence.confirmed = false;
    g_presence.diff_streak = 0;
  }
  bool should_trigger = (detected ||
                         (g_presence.confirmed &&
                          now - g_presence.last_trigger_ms >= 500));
  if (should_trigger) {
    int8_t gx = (int8_t)(((int)g_presence.centroid_x * 5) / 16 - 2);
    int8_t gy = (int8_t)(((int)g_presence.centroid_y * 3) / 12 - 1);
    /* The frame is already hardware-flipped, so mirror the gaze into real-world
       space exactly like presTask does; otherwise the behaviour gaze and the
       reported pres.x/pres.y move in opposite directions when flip/mirror is on. */
    if (camHMirror) gx = (int8_t)(-gx);
    if (camVFlip)   gy = (int8_t)(-gy);
    behavior_trigger_attention(gx, gy);
    g_presence.last_trigger_ms = now;
  }
  return detected;
}

static void apply_sensor_flip(sensor_t *sn) {
  if (!sn) return;
  if (sn->set_vflip) sn->set_vflip(sn, camVFlip ? 1 : 0);
  if (sn->set_hmirror) sn->set_hmirror(sn, camHMirror ? 1 : 0);
}

static void apply_sensor_tuning(sensor_t *sn) {
  if (!sn) return;
  if (sn->set_whitebal) sn->set_whitebal(sn, 1);
  if (sn->set_awb_gain) sn->set_awb_gain(sn, 1);
  if (sn->set_wb_mode) sn->set_wb_mode(sn, 0);
  if (sn->set_exposure_ctrl) sn->set_exposure_ctrl(sn, 1);
  if (sn->set_aec2) sn->set_aec2(sn, 1);
  if (sn->set_ae_level) sn->set_ae_level(sn, 2); // Crestere expunere/luminozitate
  if (sn->set_gain_ctrl) sn->set_gain_ctrl(sn, 1);
  if (sn->set_gainceiling) sn->set_gainceiling(sn, GAINCEILING_32X); // Amplificare mai buna in lumina slaba
  if (sn->set_bpc) sn->set_bpc(sn, 1);
  if (sn->set_wpc) sn->set_wpc(sn, 1);
  if (sn->set_raw_gma) sn->set_raw_gma(sn, 1);
  if (sn->set_lenc) sn->set_lenc(sn, 1);
  if (sn->set_dcw) sn->set_dcw(sn, 1);
  if (sn->set_special_effect) sn->set_special_effect(sn, 0);
  if (sn->set_brightness) sn->set_brightness(sn, 1); // +1 luminozitate
  if (sn->set_contrast) sn->set_contrast(sn, 2); // +2 contrast pentru claritate sporita
  if (sn->set_saturation) sn->set_saturation(sn, 1); // +1 saturatie culori
  apply_sensor_flip(sn);
}

void *cam_task_handle(void) { return (void *)presHandle; }

/* -1 means "not wired"; 0/19/20/26..37/43..46 are boot, USB, flash/PSRAM,
   UART and strapping pins on this board and must never drive a camera signal. */
static bool cam_pin_ok(int v) {
  return config_pin_valid(v);   /* one reserved-pin policy for every driver */
}

bool deskbot_cam_init(const char *pins) {
  if (!pins) return false;
  /* Exactly 14 numbers, no extra token and no garbage: atoi() used to accept
     "4x" as 4 and silently ignore a 15th pin. */
  if (strlen(pins) >= CFG_PINS_MAX) {
    ESP_LOGW(TAG, "camera pins string too long");
    return false;
  }
  int p[14];
  int n = 0;
  bool valid = true;
  const char *cur = pins;
  for (;;) {
    while (*cur == ' ' || *cur == '\t') cur++;
    if (!*cur) break;
    if (n >= 14) { ESP_LOGW(TAG, "camera pins: more than 14 numbers"); return false; }
    char *end = NULL;
    long v = strtol(cur, &end, 10);
    if (end == cur) { ESP_LOGW(TAG, "camera pins: bad number near '%s'", cur); return false; }
    if (v < -1 || v > 48 || !cam_pin_ok((int)v)) valid = false;
    p[n++] = (int)v;
    cur = end;
    while (*cur == ' ' || *cur == '\t') cur++;
    if (*cur == ',') {
      cur++;
      const char *tail = cur;
      while (*tail == ' ' || *tail == '\t') tail++;
      if (!*tail) { ESP_LOGW(TAG, "camera pins: trailing comma"); return false; }
      continue;
    }
    if (*cur == '\0') break;
    ESP_LOGW(TAG, "camera pins: unexpected character '%c'", *cur);
    return false;
  }
  if (n != 14) { ESP_LOGW(TAG, "camera pins need exactly 14 numbers"); return false; }
  if (!valid) { ESP_LOGW(TAG, "camera pins invalid (allowed: -1 or safe GPIOs; 0/19/20/26-37/43/44 refused)"); return false; }
  for (int i = 0; i < 14 && valid; i++)
    for (int j = i + 1; j < 14; j++)
      if (p[i] >= 0 && p[i] == p[j]) { ESP_LOGW(TAG, "camera pins contain a duplicate (%d)", p[i]); valid = false; break; }
  if (!valid) return false;

  camera_config_t c;
  memset(&c, 0, sizeof(c));
  c.pin_pwdn = -1;
  c.pin_reset = -1;
  c.pin_xclk = p[0];
  c.pin_sccb_sda = p[1];
  c.pin_sccb_scl = p[2];
  c.pin_d0 = p[3];
  c.pin_d1 = p[4];
  c.pin_d2 = p[5];
  c.pin_d3 = p[6];
  c.pin_d4 = p[7];
  c.pin_d5 = p[8];
  c.pin_d6 = p[9];
  c.pin_d7 = p[10];
  c.pin_vsync = p[11];
  c.pin_href = p[12];
  c.pin_pclk = p[13];
  c.xclk_freq_hz = 10000000; // 10 MHz in loc de 20 MHz -> reduce drastic incalzirea OV5640
  c.ledc_timer = LEDC_TIMER_0;
  c.ledc_channel = LEDC_CHANNEL_0;
  c.pixel_format = PIXFORMAT_JPEG;
  c.frame_size = FRAMESIZE_SVGA;
  c.jpeg_quality = 8;
  c.fb_count = 2;
  c.fb_location = CAMERA_FB_IN_PSRAM;
  c.grab_mode = CAMERA_GRAB_LATEST;
  c.sccb_i2c_port = 1;

  if (esp_camera_init(&c) != ESP_OK) {
    ESP_LOGW(TAG, "Camera init esuat");
    return false;
  }
  sensor_t *sn = esp_camera_sensor_get();
  if (sn) {
    apply_sensor_tuning(sn);
    if (sn->set_framesize) sn->set_framesize(sn, FRAMESIZE_QQVGA);
  }
  camMtx = xSemaphoreCreateMutex();
  if (!camMtx) {
    /* ok=true with a NULL mutex would crash the presence task on its first
       xSemaphoreTake(); report the camera as unavailable instead. */
    ESP_LOGE(TAG, "nu pot aloca mutex-ul camerei");
    esp_camera_deinit();
    return false;
  }
  ok = true;
  ESP_LOGI(TAG, "Camera OK (OV5640 10 MHz + software standby 0x3008)");
  return true;
}

bool cam_ok(void) { return ok; }

bool cam_photo(uint8_t **jpg, size_t *len) {
  if (!jpg || !len) return false;
  *jpg = NULL;
  *len = 0;
  if (!ok || !camMtx) return false;

  const char *why = NULL;
  if (!thermal_cam_allowed(&why)) {
    ESP_LOGW(TAG_CAM, "capture blocked (%s) SoC=%.1f C", why ? why : "?", (double)thermal_soc_celsius());
    if (thermal_state() == THERMAL_CRITICAL)
      overlay_push(OVL_HIGH, 4000, "Camera oprita: SoC prea cald!", 7);
    return false;
  }
  /* In continuous mode the whole run is accounted by thermal_cam_set_continuous;
     taking another reference here would never be released (the sensor stays on). */
  const bool photoContinuous = (camMode == 2);
  bool photoMarked = false;
  if (!photoContinuous) {
    if (!thermal_cam_mark_active()) {
      if (xSemaphoreTake(camMtx, pdMS_TO_TICKS(100)) == pdTRUE) {
        cam_sensor_standby();
        xSemaphoreGive(camMtx);
      }
      return false;
    }
    photoMarked = true;
  }

  /* held across the warm-up: the presence task would otherwise re-enter standby
     between the wake-up and the frame grab (that was the "Poza a esuat" path) */
  if (xSemaphoreTake(camMtx, pdMS_TO_TICKS(3000)) != pdTRUE) {
    ESP_LOGW(TAG_CAM, "capture skipped: camera busy");
    if (photoMarked) thermal_cam_mark_standby();
    return false;
  }

  sensor_t *sn = esp_camera_sensor_get();
  if (!sensor_has_powerdown(sn)) camSleeping = false;
  const bool wokeNow = camSleeping;        /* was parked: needs AE settling time */
  if (sn) {
    if (camSleeping) sensor_sleep_locked(sn, false);
    if (sn->set_framesize) sn->set_framesize(sn, FRAMESIZE_SVGA);
    if (sn->set_quality) sn->set_quality(sn, 6);
    apply_sensor_flip(sn);
  }

  /* Warm-up is now adaptive: a sensor that was just woken settles for ~350 ms,
     one that is already streaming needs none, so "ce vezi?" does not pay a
     fixed 650 ms tax in eco/continuous mode. Stale frames queued before the new
     exposure are still dropped, and every failed grab is retried. */
  const int64_t t0 = esp_timer_get_time();
  const int64_t budgetUs = wokeNow ? 1200000 : 400000;
  int staleLeft = wokeNow ? 3 : 1;
  if (wokeNow) vTaskDelay(pdMS_TO_TICKS(350));
  camera_fb_t *fb = NULL;
  for (int attempt = 0; attempt < 30 && esp_timer_get_time() - t0 < budgetUs; attempt++) {
    camera_fb_t *d = esp_camera_fb_get();
    if (!d) {
      ESP_LOGW(TAG_CAM, "esp_camera_fb_get esuat (incercare %d/30)", attempt + 1);
      vTaskDelay(pdMS_TO_TICKS(60));
      continue;
    }
    if (staleLeft > 0) {                   /* stale frame queued before wake-up */
      staleLeft--;
      esp_camera_fb_return(d);
      vTaskDelay(pdMS_TO_TICKS(wokeNow ? 60 : 10));
      continue;
    }
    fb = d;
    break;
  }

  bool got = false;
  if (fb) {
    if (fb->format == PIXFORMAT_JPEG && fb->len > 0 && fb->buf) {
      *jpg = (uint8_t *)cam_alloc(fb->len);
      if (*jpg) {
        memcpy(*jpg, fb->buf, fb->len);
        *len = fb->len;
        got = true;
      } else {
        ESP_LOGE(TAG_CAM, "nu pot aloca %u bytes pentru poza", (unsigned)fb->len);
      }
    } else {
      ESP_LOGW(TAG_CAM, "cadru neasteptat: fmt=%d len=%u", (int)fb->format, (unsigned)fb->len);
    }
    esp_camera_fb_return(fb);
  }

  if (sn) {
    if (sn->set_framesize) sn->set_framesize(sn, FRAMESIZE_QQVGA);
    if (sn->set_quality) sn->set_quality(sn, 6);
    apply_sensor_flip(sn);
  }
  if (photoMarked) thermal_cam_mark_standby();
  /* Use the mode snapshotted at entry: re-reading camMode here could disagree
     with photoContinuous if cam_set_mode() ran concurrently, leaving the sensor
     streaming (or parked) out of step with the thermal accounting. */
  if (!photoContinuous) {
    cam_sensor_standby();
  } else {
    for (int i = 0; i < 2; i++) {
      camera_fb_t *d = esp_camera_fb_get();
      if (d) esp_camera_fb_return(d);
    }
  }
  xSemaphoreGive(camMtx);

  if (!got) {
    heap_caps_free(*jpg);
    *jpg = NULL;
    *len = 0;
  }
  return got;
}

static void presTask(void *arg) {
  (void)arg;
  static uint8_t prevGrid[16 * 12];
  bool hasPrev = false;
  uint8_t *rgb = NULL;
  uint8_t *yPlane = NULL;
  /* Never delete this task on a transient allocation failure: cam_task_handle()
     would keep a dangling handle and the stack audit/telemetry would read freed
     TCB memory. Retry until the buffers exist. */
  while (!rgb || !yPlane) {
    heap_caps_free(rgb);
    heap_caps_free(yPlane);
    rgb = (uint8_t *)cam_alloc(160 * 120 * 3);
    yPlane = (uint8_t *)cam_alloc(160 * 120);
    if (!rgb || !yPlane) {
      ESP_LOGE(TAG, "nu pot aloca buffer RGB/Y pentru prezenta; reincerc");
      vTaskDelay(pdMS_TO_TICKS(5000));
    }
  }
  lastMoveUs = esp_timer_get_time();
  uint32_t frameCnt = 0;
  uint32_t decFail = 0;

  for (;;) {
    int mode = camMode;
    const bool continuous = (mode == 2);
    bool markedActive = false;
    if (!ok || presPaused) {
      if (ok && presPaused && !camSleeping && camMtx && xSemaphoreTake(camMtx, pdMS_TO_TICKS(50)) == pdTRUE) {
        sensor_sleep_locked(esp_camera_sensor_get(), true);
        xSemaphoreGive(camMtx);
      }
      vTaskDelay(pdMS_TO_TICKS(250));
      continue;
    }

    if (mode == 1) {
      if (!camSleeping && camMtx && xSemaphoreTake(camMtx, pdMS_TO_TICKS(100)) == pdTRUE) {
        sensor_sleep_locked(esp_camera_sensor_get(), true);
        xSemaphoreGive(camMtx);
      }
      taskENTER_CRITICAL(&presSpin);
      pres.ok = true;
      pres.moving = false;
      pres.away = false;
      pres.mode = 1;
      pres.sleeping = camSleeping;
      taskEXIT_CRITICAL(&presSpin);
      vTaskDelay(pdMS_TO_TICKS(350));
      continue;
    }

    if (mode == 0) {
      // Mod Eco (Rece): doarme in standby hardware 0x3008 intre verificari (~5% duty-cycle)
      for (int s = 0; s < 12; s++) {
        vTaskDelay(pdMS_TO_TICKS(200));
        if (camMode != 0 || presPaused || !ok) break;
      }
      if (camMode != 0 || presPaused || !ok) continue;
    } else {
      // Mod Continuu (10 MHz)
      vTaskDelay(pdMS_TO_TICKS(450));
      if (camMode != 2 || presPaused || !ok) continue;
    }

    const char *why = NULL;
    if (!thermal_cam_allowed(&why)) {
      if (camMtx && xSemaphoreTake(camMtx, pdMS_TO_TICKS(80)) == pdTRUE) {
        cam_sensor_standby();
        xSemaphoreGive(camMtx);
      }
      vTaskDelay(pdMS_TO_TICKS(1000));
      continue;
    }
    if (!continuous) {
      if (!thermal_cam_mark_active()) {
        if (camMtx && xSemaphoreTake(camMtx, pdMS_TO_TICKS(80)) == pdTRUE) {
          cam_sensor_standby();
          xSemaphoreGive(camMtx);
        }
        vTaskDelay(pdMS_TO_TICKS(1000));
        continue;
      }
      markedActive = true;
    }

    if (xSemaphoreTake(camMtx, pdMS_TO_TICKS(80)) != pdTRUE) {
      /* This capture never started; release its thermal mark. The other
         capture keeps its own reference, so the union is still counted. */
      if (markedActive) thermal_cam_mark_standby();
      continue;
    }
    sensor_t *sn = esp_camera_sensor_get();
    if (camSleeping && sn) {
      sensor_sleep_locked(sn, false);
      vTaskDelay(pdMS_TO_TICKS(110));
      camera_fb_t *stale = esp_camera_fb_get();
      if (stale) esp_camera_fb_return(stale);
    }
    camera_fb_t *fb = esp_camera_fb_get();
    bool validSize = (fb != NULL && fb->buf != NULL && fb->format == PIXFORMAT_JPEG &&
                      fb->width == 160 && fb->height == 120 && fb->len > 0);
    bool dec = validSize && fmt2rgb888(fb->buf, fb->len, PIXFORMAT_JPEG, rgb);
    if (fb) esp_camera_fb_return(fb);
    if (markedActive) thermal_cam_mark_standby();
    if (camMode != 2) cam_sensor_standby();
    xSemaphoreGive(camMtx);

    if (!dec) {
      taskENTER_CRITICAL(&presSpin);
      pres.moving = false;
      taskEXIT_CRITICAL(&presSpin);
      if (validSize && ++decFail % 20 == 1) {
        ESP_LOGW(TAG, "fmt2rgb888 esuat (%u)", (unsigned)decFail);
      }
      continue;
    }
    frameCnt++;

    for (int i = 0; i < 160 * 120; i++) {
      yPlane[i] = (uint8_t)((rgb[i * 3] + rgb[i * 3 + 1] * 2 + rgb[i * 3 + 2]) >> 2);
    }
    (void)presence_update(yPlane, 160, 120);

    uint8_t grid[16 * 12];
    int diffCnt = 0;
    float sumX = 0.0f, sumY = 0.0f;
    for (int gy = 0; gy < 12; gy++) {
      for (int gx = 0; gx < 16; gx++) {
        int px = (gy * 10 + 5) * 160 + (gx * 10 + 5);
        uint8_t luma = (uint8_t)((rgb[px * 3] + rgb[px * 3 + 1] * 2 + rgb[px * 3 + 2]) >> 2);
        int idx = gy * 16 + gx;
        grid[idx] = luma;
        if (hasPrev && abs((int)luma - (int)prevGrid[idx]) > 15) {
          diffCnt++;
          sumX += ((float)gx / 15.0f) * 2.0f - 1.0f;
          sumY += ((float)gy / 11.0f) * 2.0f - 1.0f;
        }
      }
    }
    memcpy(prevGrid, grid, sizeof(grid));
    hasPrev = true;

    // Ignora schimbarile globale bruste de lumina (ex: lampa / AEC)
    bool realMove = (diffCnt >= 3 && diffCnt <= 140);
    int64_t now = esp_timer_get_time();
    bool logArr = false, logAway = false;
    taskENTER_CRITICAL(&presSpin);
    pres.ok = true;
    pres.diff = diffCnt;
    pres.frames = frameCnt;
    pres.mode = camMode;
    pres.sleeping = camSleeping;
    if (realMove) {
      float nx = sumX / (float)diffCnt;
      float ny = sumY / (float)diffCnt;
      /* Mirror the image-space gaze into the real world exactly once. */
      if (camHMirror) nx = -nx;
      if (camVFlip) ny = -ny;
      pres.x += (nx - pres.x) * 0.30f;
      pres.y += (ny - pres.y) * 0.30f;
      pres.moving = true;
      if (wasAway) { pres.arrived = true; wasAway = false; logArr = true; }
      pres.away = false;
      lastMoveUs = now;
    } else {
      pres.moving = false;
      if (!wasAway && (now - lastMoveUs > 35LL * 1000000LL)) {
        pres.away = true;
        wasAway = true;
        logAway = true;
      }
    }
    taskEXIT_CRITICAL(&presSpin);
    if (logArr) ESP_LOGI(TAG, "Prezenta detectata! (diff=%d)", diffCnt);
    if (logAway) ESP_LOGI(TAG, "Nicio miscare 35s -> sleepy");
  }
}

void cam_set_flip(bool vflip, bool hmirror) {
  camVFlip = vflip;
  camHMirror = hmirror;
  if (ok && camMtx && xSemaphoreTake(camMtx, pdMS_TO_TICKS(500)) == pdTRUE) {
    sensor_t *sn = esp_camera_sensor_get();
    bool wasSleep = camSleeping;
    if (wasSleep) sensor_sleep_locked(sn, false);
    apply_sensor_flip(sn);
    if (wasSleep) sensor_sleep_locked(sn, true);
    xSemaphoreGive(camMtx);
  }
}

void cam_get_flip(bool *vflip, bool *hmirror) {
  if (vflip) *vflip = camVFlip;
  if (hmirror) *hmirror = camHMirror;
}

void cam_set_mode(int mode) {
  if (mode < 0 || mode > 2) mode = 0;
  /* Publish the logical mode FIRST, unconditionally: the web handler persists the
     same value in cfg and NVS, and cam_photo()/cam_get_mode() must agree with it
     even when a long capture holds camMtx and delays the sensor register write. */
  camMode = mode;
  thermal_cam_set_continuous(mode == 2);
  bool needLock = (ok && camMtx != NULL);
  if (needLock && xSemaphoreTake(camMtx, pdMS_TO_TICKS(2000)) != pdTRUE) {
    ESP_LOGW(TAG, "cam_set_mode(%d): mutex ocupat; presTask aplica starea senzorului", mode);
    taskENTER_CRITICAL(&presSpin);
    pres.mode = mode;
    taskEXIT_CRITICAL(&presSpin);
    return;
  }
  if (needLock) {
    sensor_t *sn = esp_camera_sensor_get();
    if (mode == 2) {
      const char *why = NULL;
      /* never wake a hot sensor just because the mode changed; the presence
         task will park it again, but that still adds heat at the limit */
      if (thermal_cam_allowed(&why) && camSleeping) sensor_sleep_locked(sn, false);
    } else {
      /* modes 0 and 1 both park between uses; presTask keeps it parked */
      cam_sensor_standby();
    }
    xSemaphoreGive(camMtx);
  }
  taskENTER_CRITICAL(&presSpin);
  pres.mode = camMode;
  pres.sleeping = camSleeping;
  if (mode == 1) {
    pres.moving = false;
    pres.away = false;
    pres.arrived = false;
    wasAway = false;   /* mode 1 must not report a fake arrival when it resumes */
  }
  taskEXIT_CRITICAL(&presSpin);
  ESP_LOGI(TAG, "Camera mode -> %d (%s)", camMode,
           camMode == 1 ? "Doar la poza (0C standby)" : camMode == 2 ? "Continuu 10MHz" : "Eco (Rece standby)");
}

int cam_get_mode(void) { return camMode; }

void cam_pause_presence(bool paused) { presPaused = paused; }

void cam_start_presence(bool mirror) {
  (void)mirror;   /* hardware flip flags (cam_set_flip) already describe the image */
  if (ok && !presHandle) {
    if (xTaskCreatePinnedToCore(presTask, "cam", 8192, NULL, 1, &presHandle, 0) != pdPASS &&
        xTaskCreatePinnedToCore(presTask, "cam", 6144, NULL, 1, &presHandle, 0) != pdPASS) {
      presHandle = NULL;
      ESP_LOGE(TAG, "nu pot porni task-ul de prezenta");
    }
  }
}

deskbot_presence_t cam_presence(void) {
  taskENTER_CRITICAL(&presSpin);
  deskbot_presence_t p = pres;
  p.mode = camMode;
  p.sleeping = camSleeping;
  taskEXIT_CRITICAL(&presSpin);
  return p;
}

bool cam_take_arrival(void) {
  taskENTER_CRITICAL(&presSpin);
  bool arrived = pres.arrived;
  pres.arrived = false;
  taskEXIT_CRITICAL(&presSpin);
  return arrived;
}
