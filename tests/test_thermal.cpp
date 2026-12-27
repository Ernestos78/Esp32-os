// Host tests for thermal.cpp: the SoC sensor must start at boot and the
// protection must react to real temperatures (and never lie when it fails).
#include "thermal.h"
#include "driver/temperature_sensor.h"
#include "esp_err.h"
#include <cmath>
#include <cstdio>
#include <chrono>
#include <cstring>
#include <thread>

static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

// ---- controllable fake of the ESP32-S3 internal temperature sensor ----
static float g_temp = 30.0f;
static bool  g_get_ok = true;
static int   g_range_min = 0, g_range_max = 0;
static bool  g_enabled = false;
struct temperature_sensor_t { int dummy; };
static struct temperature_sensor_t g_handle;

esp_err_t temperature_sensor_install(const temperature_sensor_config_t *cfg, temperature_sensor_handle_t *out) {
  g_range_min = cfg->range_min;
  g_range_max = cfg->range_max;
  *out = &g_handle;
  return ESP_OK;
}
esp_err_t temperature_sensor_enable(temperature_sensor_handle_t) { g_enabled = true; return ESP_OK; }
esp_err_t temperature_sensor_disable(temperature_sensor_handle_t) { g_enabled = false; return ESP_OK; }
esp_err_t temperature_sensor_uninstall(temperature_sensor_handle_t) { return ESP_OK; }
esp_err_t temperature_sensor_get_celsius(temperature_sensor_handle_t, float *out) {
  if (!g_get_ok) return ESP_ERR_INVALID_STATE;
  *out = g_temp;
  return ESP_OK;
}

static void wait_ms(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

int main() {
  thermal_init();

  // the driver must be installed with the documented range (-10..80 C); 85 was rejected
  CHECK(g_range_min == -10 && g_range_max == 80);
  CHECK(g_enabled);
  CHECK(thermal_sensor_ok());

  wait_ms(60);
  CHECK(thermal_state() == THERMAL_OK);
  CHECK(std::fabs(thermal_soc_celsius() - 30.0f) < 0.01f);

  // capture allowed while cool
  const char *why = nullptr;
  CHECK(thermal_cam_allowed(&why));

  g_temp = 70.0f; wait_ms(80);
  CHECK(thermal_state() == THERMAL_WARN);
  // entering a hot state parks the camera for a cooldown window
  CHECK(!thermal_cam_allowed(&why));
  CHECK(why && strcmp(why, "post_throttle_cooldown") == 0);

  g_temp = 76.0f; wait_ms(80);
  CHECK(thermal_state() == THERMAL_LIMIT);
  CHECK(!thermal_cam_allowed(&why));
  CHECK(why && strstr(why, "soc") != nullptr);
  CHECK(!thermal_cam_mark_active());          // a new capture must be refused

  g_temp = 80.0f; wait_ms(80);
  CHECK(thermal_state() == THERMAL_CRITICAL);
  CHECK(!thermal_cam_allowed(&why));

  // cooling down recovers
  g_temp = 40.0f; wait_ms(150);
  CHECK(thermal_state() == THERMAL_OK);

  // a dead sensor must not fake a cool chip nor a critical one
  g_temp = 76.0f; wait_ms(80);
  CHECK(thermal_state() == THERMAL_LIMIT);
  g_get_ok = false; wait_ms(120);
  CHECK(thermal_state() == THERMAL_LIMIT);    // keeps the last real reading, never fakes "cool"
  CHECK(std::fabs(thermal_soc_celsius() - 76.0f) < 0.01f);
  CHECK(!thermal_cam_allowed(&why));          // still blocked (fail safe)

  // Retry-After hints: one shared table for the HTTP handler and the panel
  CHECK(thermal_cam_retry_after_s("duty_budget") > 0);
  CHECK(thermal_cam_retry_after_s("duty_budget") <= 10);
  CHECK(thermal_cam_retry_after_s("post_throttle_cooldown") >= 30);
  CHECK(thermal_cam_retry_after_s("soc_critical") >= thermal_cam_retry_after_s("soc_limit"));
  CHECK(thermal_cam_retry_after_s("ok") == 0);
  CHECK(thermal_cam_retry_after_s(nullptr) == 0);

  printf(fails ? "test_thermal: %d FAILURES\n" : "test_thermal: ALL OK\n", fails);
  return fails ? 1 : 0;
}
