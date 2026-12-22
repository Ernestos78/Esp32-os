#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include "esp_err.h"
#include "driver/gpio.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef void *i2s_chan_handle_t;
typedef int i2s_port_t;
#define I2S_NUM_0 0
#define I2S_NUM_1 1
#define I2S_DATA_BIT_WIDTH_32BIT 32
#define I2S_DATA_BIT_WIDTH_16BIT 16
#define I2S_SLOT_MODE_MONO 1
#define I2S_SLOT_MODE_STEREO 2
typedef enum { I2S_ROLE_MASTER = 0, I2S_ROLE_SLAVE } i2s_role_t;
typedef enum { I2S_CLK_SRC_DEFAULT = 0 } i2s_clock_src_t;
#define I2S_GPIO_UNUSED (-1)
#define I2S_GPIO_OUTPUT_ENABLE 1
typedef enum { I2S_STD_SLOT_LEFT = 0, I2S_STD_SLOT_RIGHT, I2S_STD_SLOT_BOTH } i2s_std_slot_mode_t;
typedef struct { i2s_port_t id; i2s_role_t role; uint32_t dma_desc_num; uint32_t dma_frame_num; bool auto_clear; } i2s_chan_config_t;
typedef struct { int mclk; int bclk; int ws; int dout; int din; bool invert_flags; } i2s_std_gpio_config_t;
typedef struct { uint32_t sample_rate_hz; i2s_clock_src_t clk_src; int mclk_multiple; } i2s_std_clk_config_t;
typedef struct { int data_bit_width; int slot_bit_width; int slot_mode; int slot_mask; int ws_width; bool ws_pol; bool msb_right; } i2s_std_slot_config_t;
typedef struct { i2s_std_clk_config_t clk_cfg; i2s_std_slot_config_t slot_cfg; i2s_std_gpio_config_t gpio_cfg; } i2s_std_config_t;
#define I2S_CHANNEL_DEFAULT_CONFIG(i2s_num, i2s_role) ((i2s_chan_config_t){ .id = (i2s_num), .role = (i2s_role) })
#define I2S_STD_CLK_DEFAULT_CONFIG(rate) ((i2s_std_clk_config_t){ .sample_rate_hz = (rate), .clk_src = I2S_CLK_SRC_DEFAULT })
#define I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(bits_per_sample, mono_or_stereo) ((i2s_std_slot_config_t){ .data_bit_width = (bits_per_sample), .slot_mode = (mono_or_stereo) })
esp_err_t i2s_new_channel(const i2s_chan_config_t *, i2s_chan_handle_t *tx, i2s_chan_handle_t *rx);
esp_err_t i2s_channel_init_std_mode(i2s_chan_handle_t, const i2s_std_config_t *);
esp_err_t i2s_channel_enable(i2s_chan_handle_t);
esp_err_t i2s_channel_disable(i2s_chan_handle_t);
esp_err_t i2s_channel_read(i2s_chan_handle_t, void *buf, size_t len, size_t *bytes_read, uint32_t ticks);
esp_err_t i2s_channel_write(i2s_chan_handle_t, const void *buf, size_t len, size_t *bytes_written, uint32_t ticks);
esp_err_t i2s_del_channel(i2s_chan_handle_t);
#ifdef __cplusplus
}
#endif
