#pragma once
#include "esp_err.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct temperature_sensor_t *temperature_sensor_handle_t;
typedef struct { int range_min; int range_max; } temperature_sensor_config_t;
#define TEMPERATURE_SENSOR_CONFIG_DEFAULT(mn, mx) ((temperature_sensor_config_t){ .range_min = (mn), .range_max = (mx) })
esp_err_t temperature_sensor_install(const temperature_sensor_config_t *cfg, temperature_sensor_handle_t *out);
esp_err_t temperature_sensor_enable(temperature_sensor_handle_t h);
esp_err_t temperature_sensor_disable(temperature_sensor_handle_t h);
esp_err_t temperature_sensor_uninstall(temperature_sensor_handle_t h);
esp_err_t temperature_sensor_get_celsius(temperature_sensor_handle_t h, float *out);
#ifdef __cplusplus
}
#endif
