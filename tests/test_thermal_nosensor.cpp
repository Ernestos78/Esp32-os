// The SoC sensor is optional: if install fails the robot must still boot.
#include "thermal.h"
#include "driver/temperature_sensor.h"
#include <cmath>
#include <cstdio>
#include <chrono>
#include <thread>

static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

esp_err_t temperature_sensor_install(const temperature_sensor_config_t *, temperature_sensor_handle_t *out) {
  *out = nullptr;
  return ESP_ERR_NOT_FOUND;
}
esp_err_t temperature_sensor_enable(temperature_sensor_handle_t) { return ESP_FAIL; }
esp_err_t temperature_sensor_disable(temperature_sensor_handle_t) { return ESP_FAIL; }
esp_err_t temperature_sensor_uninstall(temperature_sensor_handle_t) { return ESP_FAIL; }
esp_err_t temperature_sensor_get_celsius(temperature_sensor_handle_t, float *) { return ESP_FAIL; }

int main() {
  thermal_init();
  std::this_thread::sleep_for(std::chrono::milliseconds(50));
  CHECK(!thermal_sensor_ok());
  CHECK(std::isnan(thermal_soc_celsius()));
  CHECK(thermal_state() == THERMAL_OK);        // no bogus overheat state
  const char *why = nullptr;
  CHECK(thermal_cam_allowed(&why));            // camera still usable
  CHECK(thermal_cam_mark_active());
  printf(fails ? "test_thermal_nosensor: %d FAILURES\n" : "test_thermal_nosensor: ALL OK\n", fails);
  return fails ? 1 : 0;
}
