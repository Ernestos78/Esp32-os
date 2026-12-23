#pragma once
#include <stdint.h>
#include <stddef.h>
#include "esp_err.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef enum { PIXFORMAT_RGB565 = 0, PIXFORMAT_YUV422, PIXFORMAT_GRAYSCALE, PIXFORMAT_JPEG } pixformat_t;
typedef enum { FRAMESIZE_QQVGA = 0, FRAMESIZE_QVGA, FRAMESIZE_VGA, FRAMESIZE_SVGA } framesize_t;
typedef enum { CAMERA_FB_IN_PSRAM = 0, CAMERA_FB_IN_DRAM } camera_fb_location_t;
typedef enum { CAMERA_GRAB_WHEN_EMPTY = 0, CAMERA_GRAB_LATEST } camera_grab_mode_t;
typedef enum { LEDC_TIMER_0 = 0, LEDC_TIMER_1 } ledc_timer_t;
typedef enum { LEDC_CHANNEL_0 = 0, LEDC_CHANNEL_1 } ledc_channel_t;
typedef enum { GAINCEILING_2X = 0, GAINCEILING_4X, GAINCEILING_8X, GAINCEILING_16X, GAINCEILING_32X, GAINCEILING_64X } gainceiling_t;

typedef struct { uint16_t PID; uint16_t VER; } sensor_id_t;
typedef struct _sensor sensor_t;
struct _sensor {
  sensor_id_t id;
  int (*set_reg)(sensor_t *, int, int, int);
  int (*set_framesize)(sensor_t *, framesize_t);
  int (*set_quality)(sensor_t *, int);
  int (*set_vflip)(sensor_t *, int);
  int (*set_hmirror)(sensor_t *, int);
  int (*set_whitebal)(sensor_t *, int);
  int (*set_awb_gain)(sensor_t *, int);
  int (*set_wb_mode)(sensor_t *, int);
  int (*set_exposure_ctrl)(sensor_t *, int);
  int (*set_aec2)(sensor_t *, int);
  int (*set_ae_level)(sensor_t *, int);
  int (*set_gain_ctrl)(sensor_t *, int);
  int (*set_gainceiling)(sensor_t *, gainceiling_t);
  int (*set_bpc)(sensor_t *, int);
  int (*set_wpc)(sensor_t *, int);
  int (*set_raw_gma)(sensor_t *, int);
  int (*set_lenc)(sensor_t *, int);
  int (*set_dcw)(sensor_t *, int);
  int (*set_special_effect)(sensor_t *, int);
  int (*set_brightness)(sensor_t *, int);
  int (*set_contrast)(sensor_t *, int);
  int (*set_saturation)(sensor_t *, int);
};

typedef struct {
  int pin_pwdn, pin_reset, pin_xclk, pin_sccb_sda, pin_sccb_scl;
  int pin_d0, pin_d1, pin_d2, pin_d3, pin_d4, pin_d5, pin_d6, pin_d7;
  int pin_vsync, pin_href, pin_pclk;
  int xclk_freq_hz;
  ledc_timer_t ledc_timer;
  ledc_channel_t ledc_channel;
  pixformat_t pixel_format;
  framesize_t frame_size;
  int jpeg_quality;
  size_t fb_count;
  camera_fb_location_t fb_location;
  camera_grab_mode_t grab_mode;
  int sccb_i2c_port;
} camera_config_t;

typedef struct {
  uint8_t *buf;
  size_t len;
  size_t width, height;
  pixformat_t format;
} camera_fb_t;

esp_err_t esp_camera_init(const camera_config_t *config);
esp_err_t esp_camera_deinit(void);
sensor_t *esp_camera_sensor_get(void);
camera_fb_t *esp_camera_fb_get(void);
void esp_camera_fb_return(camera_fb_t *fb);
#ifdef __cplusplus
}
#endif
