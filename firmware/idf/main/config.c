#include "config.h"
#include <string.h>
#include <stdlib.h>
#include "nvs.h"
#include "nvs_flash.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

static const char *TAG = "cfg";
static const char *NS = "deskbot";

#define CFG_SCHEMA_VER 2

/* ---- NVS access is serialised: the web server task, the UI loop (quota) and
   the boot code all touch the same handle/batch state ---- */
static SemaphoreHandle_t s_mux = NULL;

static void cfg_lock(void) {
  /* created on first use (app_main calls config_load() before any other task
     can reach this file); a double create would only leak one mutex */
  if (!s_mux) s_mux = xSemaphoreCreateMutex();
  if (s_mux) xSemaphoreTake(s_mux, portMAX_DELAY);
}

static void cfg_unlock(void) {
  if (s_mux) xSemaphoreGive(s_mux);
}

/* ---- Batch NVS write: reduce flash wear by grouping multiple sets into one commit ---- */
static nvs_handle_t s_batch_handle = 0;
static bool         s_batch_active = false;
static TaskHandle_t s_batch_owner = NULL;

/* Only the task that started the batch may write through it: without this,
   the UI (timer/quota) could commit a half-written /save transaction. */
static nvs_handle_t batch_handle_for_current_task(void) {
  return (s_batch_active && s_batch_owner == xTaskGetCurrentTaskHandle()) ? s_batch_handle : 0;
}

static bool config_begin_batch_nolock(void) {
  TaskHandle_t me = xTaskGetCurrentTaskHandle();
  if (s_batch_active) return s_batch_owner == me;
  if (nvs_open(NS, NVS_READWRITE, &s_batch_handle) != ESP_OK) {
    s_batch_handle = 0;
    return false;
  }
  s_batch_active = true;
  s_batch_owner = me;
  return true;
}

bool config_begin_batch(void) {
  cfg_lock();
  bool ok = config_begin_batch_nolock();
  cfg_unlock();
  return ok;
}

bool config_commit_batch(void) {
  cfg_lock();
  /* No active batch means config_begin_batch() failed: report it instead of
     telling the panel that settings were saved when nothing was written. */
  bool ok = false;
  if (s_batch_active && s_batch_owner == xTaskGetCurrentTaskHandle()) {
    ok = (nvs_commit(s_batch_handle) == ESP_OK);
    nvs_close(s_batch_handle);
    s_batch_handle = 0;
    s_batch_active = false;
    s_batch_owner = NULL;
  }
  cfg_unlock();
  return ok;
}

static bool config_set_str_locked(const char *key, const char *val, bool commit) {
  nvs_handle_t h = batch_handle_for_current_task();
  const bool own = (h == 0);
  if (own) {
    if (nvs_open(NS, NVS_READWRITE, &h) != ESP_OK) return false;
  }
  bool ok = (nvs_set_str(h, key, val) == ESP_OK);
  if (commit && own) ok = ok && (nvs_commit(h) == ESP_OK);
  if (own) nvs_close(h);
  return ok;
}

static bool config_set_int_locked(const char *key, int val, bool commit) {
  nvs_handle_t h = batch_handle_for_current_task();
  const bool own = (h == 0);
  if (own) {
    if (nvs_open(NS, NVS_READWRITE, &h) != ESP_OK) return false;
  }
  bool ok = (nvs_set_i32(h, key, (int32_t)val) == ESP_OK);
  if (commit && own) ok = ok && (nvs_commit(h) == ESP_OK);
  if (own) nvs_close(h);
  return ok;
}

static void migrate_nvs(void) {
  nvs_handle_t h;
  if (nvs_open("deskbot", NVS_READWRITE, &h) != ESP_OK) return;
  int32_t ver = 0;
  if (nvs_get_i32(h, "cfg_ver", &ver) != ESP_OK) ver = 0;
  if (ver < 2) {
    int32_t v;
    if (nvs_get_i32(h, "cammode", &v) != ESP_OK) nvs_set_i32(h, "cammode", 0);
    char buf[16]; size_t len = sizeof(buf);
    if (nvs_get_str(h, "aiprov", buf, &len) != ESP_OK) nvs_set_str(h, "aiprov", "auto");
    nvs_set_i32(h, "cfg_ver", CFG_SCHEMA_VER);
    nvs_commit(h);
    ESP_LOGW("cfg", "NVS migrated %ld -> %d", (long)ver, CFG_SCHEMA_VER);
  }
  nvs_close(h);
}

static void copy_str(char *dst, size_t cap, const char *src) {
  if (!cap) return;
  size_t n = src ? strlen(src) : 0;
  if (n >= cap) n = cap - 1;
  if (n > 0) memcpy(dst, src, n);
  dst[n] = '\0';
}

static void get_str(nvs_handle_t h, const char *key, char *out, size_t cap, const char *def) {
  size_t len = cap;
  esp_err_t err = nvs_get_str(h, key, out, &len);
  if (err == ESP_OK) return;
  if (err == ESP_ERR_NVS_INVALID_LENGTH) {
    /* value longer than the field: read it fully and truncate instead of
       silently falling back to the default (which would drop e.g. the SSID) */
    size_t need = 0;
    if (nvs_get_str(h, key, NULL, &need) == ESP_OK && need > 0 && need < 4096) {
      char *tmp = (char *)malloc(need);
      if (tmp) {
        size_t got = need;
        if (nvs_get_str(h, key, tmp, &got) == ESP_OK) copy_str(out, cap, tmp);
        free(tmp);
        return;
      }
    }
  }
  copy_str(out, cap, def);
}

static int get_int(nvs_handle_t h, const char *key, int def) {
  int32_t v = def;
  if (nvs_get_i32(h, key, &v) != ESP_OK) return def;
  return (int)v;
}

/* config_pin_valid() is inline in config.h: one reserved set for the camera,
   OLED, I2S, and drive_list(). */

bool config_parse_pin(const char *s, int *out) {
  if (!s || !out || !s[0]) return false;
  char *end = NULL;
  long v = strtol(s, &end, 10);
  if (end == s || *end != '\0' || v < -1 || v > 48) return false;
  *out = (int)v;
  return true;
}

static int clamp_pin(int v, int def) {
  if (v == -1) return -1;
  return config_pin_valid(v) ? v : def;
}

void config_load(deskbot_cfg_t *out) {
  if (!out) return;
  cfg_lock();
  migrate_nvs();
  memset(out, 0, sizeof(*out));
  copy_str(out->wx_city, sizeof(out->wx_city), "Chisinau");
  copy_str(out->cam_pins, CFG_PINS_MAX, "15,4,5,11,9,8,10,12,18,17,16,6,7,13");
  copy_str(out->low_pins, CFG_PINS_MAX, "47,21");
  copy_str(out->high_pins, CFG_PINS_MAX, "3");
  copy_str(out->ai_provider, sizeof(out->ai_provider), "auto");
  out->ai_model[0] = '\0';
  out->vis_model[0] = '\0';
  out->sda = 41;
  out->scl = 42;
  out->sck = 1;
  out->ws = 2;
  out->sd = 14;
  out->wake = 0;
  out->sh1106 = 0;
  out->mirror = 0;
  out->cam_mode = 0;

  nvs_handle_t h;
  if (nvs_open(NS, NVS_READONLY, &h) != ESP_OK) {
    ESP_LOGI(TAG, "no NVS config, using defaults");
    cfg_unlock();
    return;
  }
  get_str(h, "ssid", out->ssid, CFG_STR_MAX, "");
  get_str(h, "pass", out->pass, CFG_STR_MAX, "");
  get_str(h, "groqkey", out->groq_key, CFG_STR_MAX, "");
  get_str(h, "geminikey", out->gemini_key, CFG_STR_MAX, "");
  get_str(h, "mac", out->mac, sizeof(out->mac), "");
  get_str(h, "wxcity", out->wx_city, sizeof(out->wx_city), "Chisinau");
  if (!out->wx_city[0]) copy_str(out->wx_city, sizeof(out->wx_city), "Chisinau");
  get_str(h, "campins", out->cam_pins, CFG_PINS_MAX, "15,4,5,11,9,8,10,12,18,17,16,6,7,13");
  get_str(h, "lowpins", out->low_pins, CFG_PINS_MAX, "47,21");
  get_str(h, "highpins", out->high_pins, CFG_PINS_MAX, "3");
  get_str(h, "aiprov", out->ai_provider, sizeof(out->ai_provider), "auto");
  get_str(h, "aimodel", out->ai_model, sizeof(out->ai_model), "");
  get_str(h, "vismodel", out->vis_model, sizeof(out->vis_model), "");
  /* A pin value from a corrupted/hand-edited NVS must never reach a GPIO
     driver: accept only -1 (unused) or a safe GPIO, else keep the documented pin. */
  out->sda = clamp_pin(get_int(h, "sda", 41), 41);
  out->scl = clamp_pin(get_int(h, "scl", 42), 42);
  out->sck = clamp_pin(get_int(h, "sck", 1), 1);
  out->ws  = clamp_pin(get_int(h, "ws", 2), 2);
  out->sd  = clamp_pin(get_int(h, "sd", 14), 14);
  out->wake = get_int(h, "wake", 0);
  out->sh1106 = get_int(h, "sh1106", 0);
  out->mirror = get_int(h, "mirror", 0);
  out->cam_mode = get_int(h, "cammode", 0);
  if (strcmp(out->ai_provider, "groq") != 0 && strcmp(out->ai_provider, "gemini") != 0)
    copy_str(out->ai_provider, sizeof(out->ai_provider), "auto");
  /* A corrupted/hand-edited NVS must not silently put the robot in "always
     listen" (any value other than 0/1 falls through to that branch) or flip a
     boolean mode. Keep only the three documented values. */
  if (out->wake < 0 || out->wake > 2) out->wake = 0;
  out->sh1106 = out->sh1106 ? 1 : 0;
  out->mirror = out->mirror ? 1 : 0;
  if (out->cam_mode < 0 || out->cam_mode > 2) out->cam_mode = 0;
  nvs_close(h);
  cfg_unlock();
  ESP_LOGI(TAG, "config loaded (ssid='%s', groq=%s, gemini=%s, prov=%s, mod=%s, cam=%d, wake=%d)",
           out->ssid, out->groq_key[0] ? "set" : "-", out->gemini_key[0] ? "set" : "-",
           out->ai_provider, out->ai_model[0] ? out->ai_model : "auto", out->cam_mode, out->wake);
}

bool config_get_str(const char *key, char *out, size_t cap, const char *def) {
  if (!key || !out || cap == 0) return false;
  cfg_lock();
  nvs_handle_t h;
  bool ok = false;
  if (nvs_open(NS, NVS_READONLY, &h) == ESP_OK) {
    get_str(h, key, out, cap, def ? def : "");
    nvs_close(h);
    ok = true;
  } else {
    copy_str(out, cap, def);
  }
  cfg_unlock();
  return ok;
}

int config_get_int(const char *key, int def) {
  if (!key) return def;
  cfg_lock();
  nvs_handle_t h;
  int v = def;
  if (nvs_open(NS, NVS_READONLY, &h) == ESP_OK) {
    v = get_int(h, key, def);
    nvs_close(h);
  }
  cfg_unlock();
  return v;
}

bool config_set_str(const char *key, const char *val) {
  if (!key || !val) return false;
  cfg_lock();
  bool ok = config_set_str_locked(key, val, true);
  cfg_unlock();
  return ok;
}

bool config_set_int(const char *key, int val) {
  if (!key) return false;
  cfg_lock();
  bool ok = config_set_int_locked(key, val, true);
  cfg_unlock();
  return ok;
}

bool config_erase_key(const char *key) {
  if (!key) return false;
  cfg_lock();
  nvs_handle_t h = batch_handle_for_current_task();
  const bool own = (h == 0);
  if (own) {
    if (nvs_open(NS, NVS_READWRITE, &h) != ESP_OK) { cfg_unlock(); return false; }
  }
  esp_err_t err = nvs_erase_key(h, key);
  bool ok = (err == ESP_OK || err == ESP_ERR_NVS_NOT_FOUND);
  if (!ok) ESP_LOGW(TAG, "erase '%s': %s", key, esp_err_to_name(err));
  if (own) {
    ok = ok && (nvs_commit(h) == ESP_OK);
    nvs_close(h);
  }
  cfg_unlock();
  return ok;
}

/* Batch variants: write without commit; call config_commit_batch() when done */
bool config_set_str_batch(const char *key, const char *val) {
  if (!key || !val) return false;
  cfg_lock();
  /* commit=true matters if another task closed the shared batch between our
     begin and set: then the write must not be left uncommitted (lost). */
  bool ok = config_begin_batch_nolock() && config_set_str_locked(key, val, true);
  cfg_unlock();
  return ok;
}

bool config_set_int_batch(const char *key, int val) {
  if (!key) return false;
  cfg_lock();
  bool ok = config_begin_batch_nolock() && config_set_int_locked(key, val, true);
  cfg_unlock();
  return ok;
}

bool config_has_wifi(const deskbot_cfg_t *c) {
  return c && c->ssid[0] != '\0';
}

static void drive_list(const char *list, int level) {
  if (!list || !list[0]) return;
  char buf[CFG_PINS_MAX];
  copy_str(buf, sizeof(buf), list);
  char *p = buf;
  while (p && *p) {
    char *comma = strchr(p, ',');
    if (comma) *comma = '\0';
    while (*p == ' ') p++;
    /* also drop trailing spaces: config_parse_pin() rejects "47 " and the pin
       was silently skipped for a list like "47 , 21" */
    char *end = p + strlen(p);
    while (end > p && end[-1] == ' ') *--end = '\0';
    if (*p) {
      int pin = 0;
      if (!config_parse_pin(p, &pin) || pin < 1 || !config_pin_valid(pin)) {
        ESP_LOGW(TAG, "pin '%s' refuzat (invalid/flash/PSRAM/boot/USB/serial)", p);
      } else {
        gpio_reset_pin((gpio_num_t)pin);
        gpio_set_direction((gpio_num_t)pin, GPIO_MODE_OUTPUT);
        gpio_set_level((gpio_num_t)pin, level ? 1 : 0);
        ESP_LOGI(TAG, "GPIO %d = %s", pin, level ? "HIGH (3.3V)" : "LOW (GND)");
      }
    }
    p = comma ? (comma + 1) : NULL;
  }
}

void config_drive_pins(const deskbot_cfg_t *c) {
  if (!c) return;
  drive_list(c->low_pins, 0);
  drive_list(c->high_pins, 1);
}
