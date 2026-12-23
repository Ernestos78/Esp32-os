#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"
#include "driver/gpio.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef int i2c_port_t;
#define I2C_NUM_0 0
#define I2C_NUM_1 1
#define I2C_MODE_MASTER 1
#define I2C_MASTER_WRITE 0
#define I2C_MASTER_ACK 0
typedef void *i2c_cmd_handle_t;
typedef struct { int mode; gpio_num_t sda_io_num; gpio_num_t scl_io_num; bool sda_pullup_en; bool scl_pullup_en; union { struct { uint32_t clk_speed; } master; }; } i2c_config_t;
i2c_cmd_handle_t i2c_cmd_link_create(void);
void i2c_cmd_link_delete(i2c_cmd_handle_t);
esp_err_t i2c_master_start(i2c_cmd_handle_t);
esp_err_t i2c_master_stop(i2c_cmd_handle_t);
esp_err_t i2c_master_write_byte(i2c_cmd_handle_t, uint8_t, bool);
esp_err_t i2c_master_write(i2c_cmd_handle_t, const uint8_t *, size_t, bool);
esp_err_t i2c_master_cmd_begin(i2c_port_t, i2c_cmd_handle_t, uint32_t);
esp_err_t i2c_param_config(i2c_port_t, const i2c_config_t *);
esp_err_t i2c_driver_install(i2c_port_t, int mode, size_t rx, size_t tx, int flags);
esp_err_t i2c_driver_delete(i2c_port_t);
esp_err_t i2c_master_write_to_device(i2c_port_t, uint8_t addr, const uint8_t *buf, size_t len, uint32_t ticks);
#ifdef __cplusplus
}
#endif
